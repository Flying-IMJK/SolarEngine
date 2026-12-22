
using System.Collections.Generic;
using SE.Editor.SceneGraph;

namespace SE.Editor.Gizmo
{
    public sealed class TransformGizmo : TransformGizmoBase
    {
        private readonly List<ScenesGraphNode> m_Selection = new();
        private readonly List<ScenesGraphNode> m_SelectedParents = new();

        private readonly List<Transform> m_StartLocal = new();
        private Transform m_StartVolumeTransform;
        private Float3 m_StartVolumeSize;
        private Float3 m_StartLocalPosition;

        private PostFxVolumeGraphNode.FaceNode SelectedFace => m_SelectedParents.Count == 1
            ? m_SelectedParents[0] as PostFxVolumeGraphNode.FaceNode : null;
        protected override Axis TranslationAxis => SelectedFace is { } face ? (Axis)(1 << face.Axis) : Axis.None;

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
            foreach (ScenesGraphNode node in selection)
            {
                if (selection.Count == 1 && node is PostFxVolumeGraphNode.FaceNode face && !face.IsDisposed)
                {
                    m_SelectedParents.Add(face);
                    continue;
                }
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

        public override void Update(float deltaTime)
        {
            if (SelectedFace is { } face && !face.IsDisposed && !face.Owner.CanPick(Owner.Viewport))
            {
                Owner.Select(new List<ScenesGraphNode> { face.Owner });
            }
            base.Update(deltaTime);
        }

        // Test visible face controls before the FBX handles. A single press can select and drag.
        public bool TryPickFace()
        {
            if (IsTransforming || !Visible)
            {
                return false;
            }
            Ray ray = Owner.MouseRay;
            float closest = float.MaxValue;
            PostFxVolumeGraphNode.FaceNode hit = null;
            foreach (ScenesGraphNode selected in m_Selection)
            {
                if (selected.IsDisposed)
                {
                    continue;
                }
                PostFxVolumeGraphNode volume = selected is PostFxVolumeGraphNode.FaceNode current
                    ? current.Owner : selected as PostFxVolumeGraphNode;
                if (volume == null || !volume.CanPick(Owner.Viewport))
                {
                    continue;
                }
                foreach (PostFxVolumeGraphNode.FaceNode face in volume.ActorChildNodes)
                {
                    float distance = face.Pick(Owner.Viewport, ray);
                    if (distance >= 0.0f && (distance < closest || (distance == closest && face == SelectedFace)))
                    {
                        hit = face;
                        closest = distance;
                    }
                }
            }
            if (hit == null)
            {
                return false;
            }
            Owner.Select(new List<ScenesGraphNode> { hit });
            StartTransforming(fromControlPoint: true);
            return true;
        }

        protected override void OnStartTransforming()
        {
            m_StartLocal.Clear();
            foreach (ScenesGraphNode node in m_SelectedParents)
            {
                if (node is ActorGraphNode actor)
                {
                    m_StartLocal.Add(actor.Actor.LocalTransform);
                }
            }
            if (SelectedFace is { } face)
            {
                PostFxVolume volume = face.Owner.Volume;
                m_StartVolumeTransform = volume.Transform;
                m_StartLocalPosition = volume.LocalPosition;
                m_StartVolumeSize = volume.BoxSize;
            }
        }

        protected override void OnEndTransforming(bool cancelled, bool changed)
        {
            if (SelectedFace == null)
            {
                List<IUndoAction> actions = new();
                for (int i = 0; i < m_StartLocal.Count; i++)
                {
                    ActorGraphNode node = (ActorGraphNode)m_SelectedParents[i];
                    if (node.IsDisposed || node.Actor == null)
                    {
                        continue;
                    }
                    if (cancelled || !changed)
                    {
                        node.Actor.LocalTransform = m_StartLocal[i];
                    }
                    else if (node.Actor.LocalTransform != m_StartLocal[i])
                    {
                        actions.Add(new TransformObjectsAction(node.Actor, m_StartLocal[i]));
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
                return;
            }
            if (SelectedFace is not { IsDisposed: false } face || face.Owner.Volume == null)
            {
                return;
            }
            PostFxVolume volume = face.Owner.Volume;
            if (cancelled)
            {
                // Restore the original local value without a world-to-parent round trip.
                volume.BoxSize = m_StartVolumeSize;
                volume.LocalPosition = m_StartLocalPosition;
            }
            else if (volume.BoxSize != m_StartVolumeSize || volume.LocalPosition != m_StartLocalPosition)
            {
                Owner.Undo.AddAction(new TransformObjectsAction(volume, m_StartLocalPosition, m_StartVolumeSize));
            }
        }

        protected override ScenesGraphNode GetSelectedObject(int index) => m_SelectedParents[index];
        protected override Transform GetSelectedTransform(int index) => m_SelectedParents[index].Transform;

        protected override void SetSelectedTransform(int index, Transform value)
        {
            ScenesGraphNode node = m_SelectedParents[index];
            if (node is PostFxVolumeGraphNode.FaceNode face && !face.IsDisposed)
            {
                face.Resize(m_StartVolumeTransform, m_StartVolumeSize, value.Translation - m_StartTransforms[index].Translation);
                return;
            }
            if (!node.IsDisposed && node.Transform != value)
            {
                node.Transform = value;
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
            List<ScenesGraphNode> selection = Owner.IsControlDown && SelectedFace == null
                ? new List<ScenesGraphNode>(Owner.SceneGraphRoot.Selection) : new List<ScenesGraphNode>();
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
            if (node == null || node.IsDisposed)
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
