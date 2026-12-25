
using System.Collections.Generic;
using SE.Editor.SceneGraph;

namespace SE.Editor.Gizmo
{
    public sealed class TransformGizmo : TransformGizmoBase
    {
        private readonly List<ScenesGraphNode> m_Selection = new();
        private readonly List<ScenesGraphNode> m_SelectedParents = new();

        protected override Axis TranslationAxis
        {
            get
            {
                if (SelectionCount == 1)
                {
                    return m_SelectedParents[0].TranslationAxis;
                }
                return Axis.None;
            }
        }

        public IReadOnlyList<ScenesGraphNode> Selection => m_Selection;
        public IReadOnlyList<ScenesGraphNode> SelectedParents => m_SelectedParents;
        protected override int SelectionCount => m_SelectedParents.Count;

        public TransformGizmo(IGizmoOwner owner) : base(owner) { }

        public override void OnSelectionChanged(List<ScenesGraphNode> selection)
        {
            CancelTransforming();
            m_Selection.Clear();
            m_Selection.AddRange(selection);
            m_SelectedParents.Clear();
            if (selection.Count > 0 && selection[0] is ActorChildNode control)
            {
                if (selection.TrueForAll(item => item is ActorChildNode child && !child.IsDisposed &&
                    child.CanBeSelectedDirectly && child.ParentNode == control.ParentNode))
                {
                    m_SelectedParents.AddRange(selection);
                }
                return;
            }
            foreach (ScenesGraphNode node in selection)
            {
                if (node is not ActorGraphNode actor || node is RootGraphNode || node is SceneGraphNode || actor.Actor == null || node.IsDisposed)
                {
                    continue;
                }
                // A selected ancestor already transforms its descendants through the native hierarchy.
                bool selectedParent = false;
                for (ScenesGraphNode parent = node.ParentNode; parent != null; parent = parent.ParentNode)
                {
                    if (selection.Contains(parent) && parent is not SceneGraphNode && parent is not RootGraphNode)
                    {
                        selectedParent = true;
                        break;
                    }
                }
                if (!selectedParent)
                {
                    m_SelectedParents.Add(node);
                }
            }
        }

        protected override void OnStartTransforming()
        {
            foreach (ScenesGraphNode node in m_SelectedParents)
            {
                node.OnStartTransforming();
            }
        }

        protected override void OnEndTransforming(bool cancelled, bool changed)
        {
            List<IUndoAction> actions = new();
            foreach (ScenesGraphNode node in m_SelectedParents)
            {
                if (node.IsDisposed)
                {
                    continue;
                }
                IUndoAction action = node.OnEndTransforming(cancelled || !changed);
                if (action != null)
                {
                    actions.Add(action);
                }
            }
            if (actions.Count == 1)
            {
                Owner.Undo.AddAction(actions[0]);
            }
            else if (actions.Count > 1)
            {
                Owner.Undo.AddAction(new MultiUndoAction("Transform Actors", actions));
            }
        }

        protected override ScenesGraphNode GetSelectedObject(int index) => m_SelectedParents[index];
        protected override Transform GetSelectedTransform(int index) => m_SelectedParents[index].Transform;

        protected override void SetSelectedTransform(int index, Transform value)
        {
            ScenesGraphNode node = m_SelectedParents[index];
            if (!node.IsDisposed)
            {
                node.ApplyTransform(m_StartTransforms[index], value, index == SelectionCount - 1);
            }
        }

        public override void Pick()
        {
            if (IsTransforming || !Owner.Viewport.IsPointerOverScene)
            {
                return;
            }
            float closest = float.MaxValue;
            ScenesGraphNode hit = null;
            PickNode(Owner.SceneGraphRoot, Owner.MouseRay, ref closest, ref hit);
            List<ScenesGraphNode> selection = new();
            if (Owner.IsControlDown && (m_Selection.Count == 0 || m_Selection[0] is not ActorChildNode))
            {
                selection.AddRange(m_Selection);
            }
            if (hit != null)
            {
                if (selection.Contains(hit))
                {
                    selection.Remove(hit);
                }
                else
                {
                    selection.Add(hit);
                }
            }
            Owner.Select(selection);
        }

        private void PickNode(ScenesGraphNode node, Ray ray, ref float closest, ref ScenesGraphNode hit)
        {
            if (node == null || node.IsDisposed || node is ActorChildNode)
            {
                return;
            }
            if (node is not SceneGraphNode && node is not RootGraphNode)
            {
                float distance = node.RayCastSelf(Owner.Viewport, ray);
                if (distance >= 0.0f && distance < closest)
                {
                    closest = distance;
                    hit = node;
                }
            }
            foreach (ScenesGraphNode child in node.ChildNodes)
            {
                PickNode(child, ray, ref closest, ref hit);
            }
        }
    }
}
