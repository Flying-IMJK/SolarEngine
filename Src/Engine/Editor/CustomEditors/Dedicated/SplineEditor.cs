using System;
using SE.Editor.GUI;
using SE.Editor.SceneGraph;
using SE.GUI;

namespace SE.Editor
{
    [CustomEditor(typeof(Spline))]
    internal sealed class SplineEditor : ActorEditor
    {
        private SplineGraphNode m_Node;
        private LabelElement m_Summary;
        private Button m_Index;
        private Button m_Previous;
        private Button m_Next;
        private GroupElement m_PointGroup;
        private EnumComboBox m_Type;
        private readonly FloatValueBox[,] m_Boxes = new FloatValueBox[5, 3];
        private int m_IndexValue = -1;
        private SplinePoint[] m_BeforeSlide;
        private int[] m_SlideSelection;

        public override void Initialize(LayoutElementsContainer layout)
        {
            base.Initialize(layout);
            if (Values.Count != 1 || Values[0] is not Spline spline ||
                Editor.Instance.Scene.GetActorNode(spline) is not SplineGraphNode node)
            {
                return;
            }

            m_Node = node;
            GroupElement controls = OnGroup(layout, "Control Points");
            m_Summary = controls.Label(string.Empty);
            UniformGridPanel commands = new()
            {
                Parent = controls.ContainerControl,
                Height = Button.DefaultHeight,
                SlotsHorizontally = 3,
                SlotsVertically = 1,
                SlotSpacing = new Float2(2, 0)
            };
            Button add = new() { Parent = commands, Text = "Add Point" };
            add.Clicked += node.AddPoint;
            Button linear = new() { Parent = commands, Text = "Linear All" };
            linear.Clicked += () => node.SetPointType(SplinePointType.Linear, true);
            Button smooth = new() { Parent = commands, Text = "Smooth All" };
            smooth.Clicked += () => node.SetPointType(SplinePointType.Auto, true);

            UniformGridPanel navigation = new()
            {
                Parent = controls.ContainerControl,
                Height = Button.DefaultHeight,
                SlotsHorizontally = 3,
                SlotsVertically = 1,
                SlotSpacing = new Float2(2, 0)
            };
            m_Previous = new Button { Parent = navigation, Text = "Previous" };
            m_Previous.Clicked += () => node.SelectPoints(m_IndexValue - 1);
            m_Index = new Button { Parent = navigation };
            m_Index.Clicked += () =>
            {
                if (m_IndexValue < 0)
                {
                    node.SelectPoints(0);
                }
                else
                {
                    node.SelectPoints();
                }
            };
            m_Next = new Button { Parent = navigation, Text = "Next" };
            m_Next.Clicked += () => node.SelectPoints(m_IndexValue + 1);

            m_PointGroup = OnGroup(layout, "Selected Point");
            m_Type = new EnumComboBox(typeof(SplinePointType))
            {
                Parent = m_PointGroup.AddPropertyItem("Type").ContainerControl,
                Height = ComboBox.DefaultHeight
            };
            m_Type.ValueChanged += () =>
            {
                if (!IsSetBlocked && m_IndexValue >= 0)
                {
                    node.SetPointType((SplinePointType)m_Type.EnumTypeValue);
                }
            };

            string[] labels = { "Position", "Rotation", "Scale", "Tangent In", "Tangent Out" };
            for (int row = 0; row < labels.Length; row++)
            {
                UniformGridPanel grid = new()
                {
                    Parent = m_PointGroup.AddPropertyItem(labels[row]).ContainerControl,
                    Height = TextBox.DefaultHeight,
                    SlotsHorizontally = 3,
                    SlotsVertically = 1,
                    ClipChildren = false
                };
                for (int axis = 0; axis < 3; axis++)
                {
                    int field = row;
                    int component = axis;
                    FloatValueBox box = new();
                    if (row == 1)
                    {
                        box.Category = Utils.ValueCategory.Angle;
                    }
                    _ = new AxisValuePanel(axis, box) { Parent = grid };
                    box.SlidingStart += () =>
                    {
                        m_BeforeSlide = node.Points;
                        m_SlideSelection = node.SelectedIndices();
                    };
                    box.ValueChanged += () => OnComponentChanged(field, component);
                    box.SlidingEnd += EndSlide;
                    m_Boxes[row, axis] = box;
                }
            }

            UniformGridPanel actions = new()
            {
                Parent = m_PointGroup.ContainerControl,
                Height = Button.DefaultHeight,
                SlotsHorizontally = 2,
                SlotsVertically = 1,
                SlotSpacing = new Float2(2, 0)
            };
            Button duplicate = new() { Parent = actions, Text = "Duplicate" };
            duplicate.Clicked += node.DuplicatePoints;
            Button delete = new() { Parent = actions, Text = "Delete" };
            delete.Clicked += node.DeletePoints;
        }

        private void EndSlide()
        {
            if (m_BeforeSlide != null && m_Node != null && !m_Node.IsDisposed)
            {
                m_Node.RecordEdit(m_BeforeSlide, m_SlideSelection);
            }
            m_BeforeSlide = null;
            m_SlideSelection = null;
        }

        protected override void Deinitialize()
        {
            EndSlide();
            m_Node = null;
            m_IndexValue = -1;
            base.Deinitialize();
        }

        private void OnComponentChanged(int field, int component)
        {
            if (IsSetBlocked || m_Node == null || m_Node.IsDisposed || m_IndexValue < 0 || m_IndexValue >= m_Node.Points.Length)
            {
                return;
            }
            SplinePoint[] before = m_Node.Points;
            SplinePoint point = before[m_IndexValue];
            float value = m_Boxes[field, component].GetValue();
            switch (field)
            {
                case 0:
                    point.LocalTransform.Translation[component] = value;
                    break;
                case 1:
                    Float3 angles = point.LocalTransform.Orientation.EulerAngles;
                    angles[component] = value;
                    point.LocalTransform.Orientation = Quaternion.Euler(angles);
                    break;
                case 2:
                    point.LocalTransform.Scale[component] = value;
                    break;
                case 3:
                    point.TangentIn[component] = value;
                    m_Node.Spline.SetTangent(m_IndexValue, true, point.TangentIn);
                    break;
                case 4:
                    point.TangentOut[component] = value;
                    m_Node.Spline.SetTangent(m_IndexValue, false, point.TangentOut);
                    break;
            }
            if (field < 3)
            {
                m_Node.Spline.SetPoint(m_IndexValue, point);
            }
            if (m_BeforeSlide == null)
            {
                m_Node.RecordEdit(before, m_Node.SelectedIndices());
            }
        }

        public override void Refresh()
        {
            base.Refresh();
            if (m_Node == null || m_Node.IsDisposed || m_Node.Spline == null)
            {
                return;
            }

            int count = m_Node.Points.Length;
            m_Summary.Label.Text = $"Points  {count}     Length  {m_Node.Spline.Length:0.##}";
            SceneModule scene = Editor.Instance.Scene;
            m_IndexValue = -1;
            if (scene.SelectionCount > 0 && scene.Selection[0] is SplineGraphNode.PointNode point && point.Owner == m_Node)
            {
                m_IndexValue = point.Index;
            }

            m_Previous.Enabled = m_IndexValue > 0;
            m_Next.Enabled = m_IndexValue + 1 < count;
            m_Index.Enabled = count > 0;
            m_Index.Text = "Select First";
            m_Index.TooltipText = "Select the first point";
            m_PointGroup.Panel.Visible = m_IndexValue >= 0 && m_IndexValue < count;
            if (!m_PointGroup.Panel.Visible)
            {
                return;
            }
            m_Index.Text = $"Point {m_IndexValue}";
            m_Index.TooltipText = "Select the spline actor";
            m_PointGroup.Panel.HeaderText = $"Point {m_IndexValue} · Local";
            if (scene.SelectionCount > 1)
            {
                m_PointGroup.Panel.HeaderText = $"{scene.SelectionCount} Points · Type applies to all";
            }
            SplinePoint selected = m_Node.Points[m_IndexValue];
            m_Type.EnumTypeValue = selected.Type;
            for (int row = 0; row < 5; row++)
            {
                Float3 vector = selected.LocalTransform.Translation;
                switch (row)
                {
                    case 1:
                        vector = selected.LocalTransform.Orientation.EulerAngles;
                        break;
                    case 2:
                        vector = selected.LocalTransform.Scale;
                        break;
                    case 3:
                        vector = selected.TangentIn;
                        break;
                    case 4:
                        vector = selected.TangentOut;
                        break;
                }
                for (int axis = 0; axis < 3; axis++)
                {
                    FloatValueBox box = m_Boxes[row, axis];
                    box.Enabled = scene.SelectionCount == 1 && (row < 3 || selected.Type != SplinePointType.Linear);
                    if (!box.IsEditing && !box.IsSliding)
                    {
                        box.SetValue(vector[axis]);
                    }
                }
            }
        }
    }
}
