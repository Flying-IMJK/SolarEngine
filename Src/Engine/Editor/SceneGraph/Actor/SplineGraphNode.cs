using System;
using System.Collections.Generic;
using System.Linq;
using SE.Editor.GUI;
using SE.Editor.Gizmo;

namespace SE.Editor.SceneGraph
{
    public sealed class SplineGraphNode : ActorGraphNode
    {
        public Spline Spline => (Spline)Actor;
        internal SplinePoint[] Points { get; private set; }
        private Float3[] m_Samples;
        private SplinePoint[] m_StartPoints;
        private SplinePoint[] m_DragPoints;
        private int[] m_StartIndices;

        public SplineGraphNode(ScenesGraphFactory factory, Spline spline) : base(factory, spline)
        {
            OnSplineUpdated(spline);
            spline.SplineUpdated += OnSplineUpdated;
        }

        public override void OnDispose()
        {
            if (!IsDisposed && Spline != null)
            {
                Spline.SplineUpdated -= OnSplineUpdated;
            }
            base.OnDispose();
        }

        private void OnSplineUpdated(Spline spline)
        {
            m_Samples = null;
            Points = spline.Points ?? Array.Empty<SplinePoint>();
            // An external insertion or deletion invalidates the saved indices. Do not undo that change on cancellation.
            if (m_StartPoints != null && m_StartPoints.Length != Points.Length)
            {
                m_StartPoints = null;
                m_DragPoints = null;
                m_StartIndices = null;
                Editor.Instance.Scene.Select(this);
            }
            if (ActorChildNodes.Count > Points.Length * 3 && Root != null &&
                Root.Selection.Any(node => node is PointNode point && point.Owner == this && point.Index >= Points.Length))
            {
                Editor.Instance.Scene.Select(this);
            }
            while (ActorChildNodes.Count > Points.Length * 3)
            {
                ActorChildNodes[^1].Dispose();
            }
            // One point followed by its two handle nodes. Only the owning actor appears in the tree.
            for (int i = ActorChildNodes.Count / 3; i < Points.Length; i++)
            {
                AddChildNode(new PointNode(this, i, 0));
                AddChildNode(new PointNode(this, i, -1));
                AddChildNode(new PointNode(this, i, 1));
            }
        }

        public override bool CanPick(EditorGizmoViewport viewport)
        {
            if (IsDisposed || Spline == null || !Spline.IsActiveInHierarchy)
            {
                return false;
            }
            RenderView view = viewport.RenderTask.View;
            return view.DrawGizmos && (view.RenderLayersMask.Mask & (1u << Spline.Layer)) != 0;
        }

        public override float RayCastSelf(EditorGizmoViewport viewport, Ray ray)
        {
            return PickCurve(viewport, ray, out _);
        }

        public float PickCurve(EditorGizmoViewport viewport, Ray ray, out float key)
        {
            key = -1.0f;
            if (!CanPick(viewport))
            {
                return -1.0f;
            }
            m_Samples ??= Spline.GetSamples();
            if (m_Samples.Length == 1 || Spline.Length == 0.0f)
            {
                return PickSegment(viewport, ray, m_Samples[0], m_Samples[0], 7.0f, out _);
            }

            float closest = float.MaxValue;
            float bestOffset = float.MaxValue;
            int segments = Spline.SegmentCount;
            for (int i = 1; i < m_Samples.Length; i++)
            {
                float distance = PickSegment(viewport, ray, m_Samples[i - 1], m_Samples[i], 5.0f, out float t);
                if (distance < 0.0f)
                {
                    continue;
                }
                Float3 hit = Float3.Lerp(m_Samples[i - 1], m_Samples[i], t);
                float offset = (hit - ray.GetPoint(distance)).LengthSquared;
                if (!viewport.UseOrthographicProjection)
                {
                    float depth = Float3.Dot(hit - viewport.ViewPosition, viewport.ViewDirection);
                    offset /= depth * depth;
                }
                if (offset < bestOffset || (offset == bestOffset && distance < closest))
                {
                    bestOffset = offset;
                    closest = distance;
                    key = (i - 1 + t) * segments / (m_Samples.Length - 1);
                }
            }
            if (key < 0.0f)
            {
                return -1.0f;
            }
            return closest;
        }

        public override void OnViewportContextMenu(EditorGizmoViewport viewport)
        {
            Ray ray = viewport.MouseRay;
            PointNode hit = PickControl(viewport, ray, out _) as PointNode;
            float key = -1.0f;
            if (hit == null && PickCurve(viewport, ray, out key) < 0.0f)
            {
                return;
            }

            ContextMenu menu = new();
            if (hit != null)
            {
                if (hit.Handle != 0 || !Root.Selection.Contains(hit))
                {
                    SelectPoints(hit.Index);
                }
                menu.AddButton("Duplicate Point", "Ctrl+D", Editor.Instance.Scene.Duplicate);
                menu.AddButton("Delete Point", "Delete", Editor.Instance.Scene.Delete);
                menu.AddSeparator();
                hit.OnContextMenu(menu, Editor.Instance.Windows.EditScene);
            }
            else
            {
                if (key > 0.0f && key < Spline.SegmentCount && key != Mathf.Floor(key))
                {
                    menu.AddButton("Insert Point Here", () => Split(key));
                }
                menu.AddButton("Add Point", AddPoint);
            }
            menu.Show(viewport, viewport.MousePosition);
        }

        internal int[] SelectedIndices()
        {
            return Root.Selection.OfType<PointNode>().Where(point => point.Owner == this).Select(point => point.Index).Distinct().OrderBy(index => index).ToArray();
        }

        internal void SelectPoints(params int[] indices)
        {
            List<ScenesGraphNode> selection = new();
            foreach (int index in indices)
            {
                if (index >= 0 && index < Points.Length)
                {
                    selection.Add(ActorChildNodes[index * 3]);
                }
            }
            if (selection.Count == 0)
            {
                selection.Add(this);
            }
            Editor.Instance.Scene.Select(selection);
        }

        internal void RecordEdit(SplinePoint[] before, int[] selection)
        {
            if (!before.SequenceEqual(Points))
            {
                Editor.Instance.Undo.AddAction(new EditSplineAction(this, before, selection));
            }
        }

        internal void AddPoint()
        {
            Editor.Instance.Scene.FinishEditing();
            SplinePoint[] before = Points;
            int[] selection = SelectedIndices();
            SplinePoint next = new() { LocalTransform = SE.Transform.Identity, Type = SplinePointType.Auto };
            if (before.Length > 0)
            {
                next.LocalTransform = before[^1].LocalTransform;
                Float3 delta = Float3.Forward * 100.0f;
                if (before.Length > 1)
                {
                    Float3 last = next.LocalTransform.Translation - before[^2].LocalTransform.Translation;
                    if (last.LengthSquared > 0.000001f)
                    {
                        delta = last;
                    }
                }
                next.LocalTransform.Translation += delta;
            }
            Spline.AddPoint(next);
            SelectPoints(before.Length);
            RecordEdit(before, selection);
        }

        internal void Split(float key)
        {
            Editor.Instance.Scene.FinishEditing();
            SplinePoint[] before = Points;
            int[] selection = SelectedIndices();
            int index = Spline.SplitSegment(key);
            if (index >= 0)
            {
                SelectPoints(index);
                RecordEdit(before, selection);
            }
        }

        internal void DeletePoints()
        {
            int[] selection = SelectedIndices();
            if (selection.Length == 0)
            {
                return;
            }
            SplinePoint[] before = Points;
            List<SplinePoint> points = new(before);
            for (int i = selection.Length - 1; i >= 0; i--)
            {
                points.RemoveAt(selection[i]);
            }
            Spline.Points = points.ToArray();
            SelectPoints(Math.Min(selection[0], points.Count - 1));
            RecordEdit(before, selection);
        }

        internal void DuplicatePoints()
        {
            int[] selection = SelectedIndices();
            if (selection.Length == 0)
            {
                return;
            }
            SplinePoint[] before = Points;
            List<SplinePoint> points = new(before);
            int[] duplicated = new int[selection.Length];
            for (int i = 0; i < selection.Length; i++)
            {
                duplicated[i] = selection[i] + i + 1;
                points.Insert(duplicated[i], before[selection[i]]);
            }
            Spline.Points = points.ToArray();
            SelectPoints(duplicated);
            RecordEdit(before, selection);
        }

        internal void SetPointType(SplinePointType type, bool all = false)
        {
            Editor.Instance.Scene.FinishEditing();
            int[] selection = SelectedIndices();
            SplinePoint[] before = Points;
            SplinePoint[] points = (SplinePoint[])before.Clone();
            int count = selection.Length;
            if (all)
            {
                count = points.Length;
            }
            for (int j = 0; j < count; j++)
            {
                int i = j;
                if (!all)
                {
                    i = selection[j];
                }
                if (points[i].Type == SplinePointType.Linear && (type == SplinePointType.Aligned || type == SplinePointType.Free))
                {
                    points[i].TangentIn = points[i].TangentOut;
                }
                points[i].Type = type;
            }
            Spline.Points = points;
            RecordEdit(before, selection);
        }

        public sealed class PointNode : ActorChildNode<SplineGraphNode>
        {
            public SplineGraphNode Owner => Node;
            public int Handle { get; }
            public override bool CanDelete => true;
            public override bool CanDuplicate => true;
            public override bool CanBeSelectedDirectly
            {
                get
                {
                    if (Root == null || (Root.Selection.Count > 1 && Root.Selection[0] is ActorGraphNode))
                    {
                        return false;
                    }
                    return Handle == 0 || HandleVisible;
                }
            }

            public override void Delete() => Node.DeletePoints();
            public override void Duplicate() => Node.DuplicatePoints();

            public override BoundingBox FocusBounds
            {
                get
                {
                    Float3 position = Transform.Translation;
                    return new BoundingBox(position - new Float3(10.0f), position + new Float3(10.0f));
                }
            }

            public override SceneGraphNode ParentScene => Node?.ParentScene;
            public override SE.Object GetEditableObject() => Node?.Spline;

            public PointNode(SplineGraphNode node, int index, int handle) : base(node, Guid.NewGuid(), index)
            {
                Handle = handle;
            }

            public override void OnControlPressed(EditorGizmoViewport viewport)
            {
                if (viewport.IsControlDown && Handle == 0)
                {
                    List<ScenesGraphNode> selection = new();
                    foreach (ScenesGraphNode selected in Root.Selection)
                    {
                        if (selected is PointNode point && point.Handle == 0 && point.Owner == Node)
                        {
                            selection.Add(point);
                        }
                    }
                    if (!selection.Remove(this))
                    {
                        selection.Add(this);
                    }
                    if (selection.Count == 0)
                    {
                        selection.Add(Node);
                    }
                    viewport.Select(selection);
                    return;
                }

                TransformGizmo gizmo = viewport.TransformGizmo;
                if (Handle != 0)
                {
                    gizmo.ActiveMode = TransformGizmoBase.Mode.Translate;
                }
                if (!Root.Selection.Contains(this))
                {
                    viewport.Select(new List<ScenesGraphNode> { this });
                }
                if (gizmo.ActiveMode == TransformGizmoBase.Mode.Translate)
                {
                    gizmo.StartTransforming(fromControlPoint: true);
                }
                else if (gizmo.ActiveMode == TransformGizmoBase.Mode.Scale)
                {
                    gizmo.StartTransforming();
                }
            }

            public override void UpdateSelection(EditorGizmoViewport viewport)
            {
                if (!Node.CanPick(viewport))
                {
                    Node.SelectPoints();
                }
                else if (Handle != 0 && (!HandleVisible || viewport.TransformGizmo.ActiveMode != TransformGizmoBase.Mode.Translate))
                {
                    Node.SelectPoints(Index);
                }
            }

            private bool HandleVisible
            {
                get
                {
                    if (Node.Points.Length < 2 || Node.Points[Index].Type == SplinePointType.Linear ||
                        !Root.Selection.Any(item => item is PointNode p && p.Owner == Node && p.Index == Index))
                    {
                        return false;
                    }
                    if (Handle > 0)
                    {
                        return Node.Spline.ClosedLoop || Index < Node.Points.Length - 1;
                    }
                    int previous = (Index + Node.Points.Length - 1) % Node.Points.Length;
                    return (Node.Spline.ClosedLoop || Index > 0) && Node.Points[previous].Type != SplinePointType.Linear;
                }
            }

            public override Transform Transform
            {
                get
                {
                    SplinePoint point = Node.Points[Index];
                    Transform local = point.LocalTransform;
                    if (Handle < 0)
                    {
                        local.Translation -= point.TangentIn / 3.0f;
                    }
                    else if (Handle > 0)
                    {
                        local.Translation += point.TangentOut / 3.0f;
                    }
                    return Node.Transform.LocalToWorld(local);
                }
                set
                {
                    SplinePoint point = Node.Points[Index];
                    if (Handle == 0)
                    {
                        point.LocalTransform = Node.Transform.WorldToLocal(value);
                        Node.Spline.SetPoint(Index, point);
                    }
                    else
                    {
                        Float3 offset = Node.Transform.WorldToLocal(value.Translation) - point.LocalTransform.Translation;
                        Node.Spline.SetTangent(Index, Handle < 0, offset * (3.0f * Handle));
                    }
                }
            }

            public override void OnStartTransforming()
            {
                // All selected points share one immutable snapshot and one working array.
                if (Node.m_StartPoints == null)
                {
                    Node.m_StartPoints = Node.Points;
                    Node.m_StartIndices = Node.SelectedIndices();
                    if (Handle == 0)
                    {
                        Node.m_DragPoints = (SplinePoint[])Node.Points.Clone();
                    }
                }
            }

            public override void ApplyTransform(Transform start, Transform value, bool lastInSelection)
            {
                if (Handle != 0)
                {
                    if (value.Translation != Transform.Translation)
                    {
                        Transform = value;
                    }
                    return;
                }

                // Preserve untouched local components instead of round-tripping them through the parent.
                Transform local = Node.m_StartPoints[Index].LocalTransform;
                Transform next = Node.Transform.WorldToLocal(value);
                if (start.Translation != value.Translation)
                {
                    local.Translation = next.Translation;
                }
                if (start.Orientation != value.Orientation)
                {
                    local.Orientation = next.Orientation;
                }
                if (start.Scale != value.Scale)
                {
                    local.Scale = next.Scale;
                }
                Node.m_DragPoints[Index].LocalTransform = local;
                if (lastInSelection)
                {
                    Node.Spline.Points = Node.m_DragPoints;
                }
            }

            public override IUndoAction OnEndTransforming(bool cancelled)
            {
                SplinePoint[] before = Node.m_StartPoints;
                if (before == null)
                {
                    return null;
                }
                int[] selection = Node.m_StartIndices;
                Node.m_StartPoints = null;
                Node.m_DragPoints = null;
                Node.m_StartIndices = null;
                if (Node.Spline == null || before.SequenceEqual(Node.Points))
                {
                    return null;
                }
                if (cancelled)
                {
                    Node.Spline.Points = before;
                    return null;
                }
                return new EditSplineAction(Node, before, selection);
            }

            public override void OnContextMenu(ContextMenu contextMenu, EditorWindow window)
            {
                contextMenu.AddButton("Linear", () => Node.SetPointType(SplinePointType.Linear)).Icon = EditorIcons.SplineLinear64;
                contextMenu.AddButton("Auto", () => Node.SetPointType(SplinePointType.Auto)).Icon = EditorIcons.SplineSmoothIn64;
                contextMenu.AddButton("Auto Clamped", () => Node.SetPointType(SplinePointType.AutoClamped)).Icon = EditorIcons.SplineSmoothIn64;
                contextMenu.AddButton("Aligned", () => Node.SetPointType(SplinePointType.Aligned)).Icon = EditorIcons.SplineAligned64;
                contextMenu.AddButton("Free", () => Node.SetPointType(SplinePointType.Free)).Icon = EditorIcons.SplineFree64;
            }
        }
    }
}
