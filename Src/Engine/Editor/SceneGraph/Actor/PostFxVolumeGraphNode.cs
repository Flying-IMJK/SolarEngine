using System;
using SE.Editor.Gizmo;

namespace SE.Editor.SceneGraph
{
    public sealed class PostFxVolumeGraphNode : ActorGraphNode
    {
        public PostFxVolume Volume => (PostFxVolume)Actor;

        public PostFxVolumeGraphNode(ScenesGraphFactory factory, PostFxVolume volume) : base(factory, volume)
        {
            for (int i = 0; i < 6; i++)
            {
                AddChildNode(new FaceNode(this, i));
            }
        }

        public override bool CanPick(EditorGizmoViewport viewport)
        {
            if (IsDisposed || Volume == null || !Volume.IsActiveInHierarchy || Volume.IsUnbound)
            {
                return false;
            }
            RenderView view = viewport.RenderTask.View;
            return view.DrawGizmos && (view.RenderLayersMask.Mask & (1u << Volume.Layer)) != 0;
        }

        public override float RayCastSelf(EditorGizmoViewport viewport, Ray ray)
        {
            if (!CanPick(viewport))
            {
                return -1.0f;
            }

            // Only the twelve edges participate. The interior stays transparent to scene picks.
            OrientedBoundingBox box = new OrientedBoundingBox { Extents = Volume.BoxSize * 0.5f, Transformation = Transform };
            Float3[] corners = box.GetCorners();
            float closest = float.MaxValue;
            for (int i = 0; i < 4; i++)
            {
                int next = (i + 1) % 4;
                TestEdge(corners[i], corners[next]);
                TestEdge(corners[i + 4], corners[next + 4]);
                TestEdge(corners[i], corners[i + 4]);
            }
            return closest == float.MaxValue ? -1.0f : closest;

            void TestEdge(Float3 a, Float3 b)
            {
                float distance = PickSegment(viewport, ray, a, b, 4.0f, out _);
                if (distance >= 0.0f && distance < closest)
                {
                    closest = distance;
                }
            }
        }

        public sealed class FaceNode : ActorChildNode<PostFxVolumeGraphNode>
        {
            private Transform m_StartTransform;
            private Float3 m_StartLocalPosition;
            private Float3 m_StartSize;

            public FaceNode(PostFxVolumeGraphNode node, int index) : base(node, Guid.NewGuid(), index) { }

            public PostFxVolumeGraphNode Owner => Node;
            public override bool CanBeSelectedDirectly => true;
            public override TransformGizmoBase.Axis TranslationAxis => (TransformGizmoBase.Axis)(1 << Axis);
            public override SceneGraphNode ParentScene => Node?.ParentScene;
            public override SE.Object GetEditableObject() => Node?.Volume;
            public int Axis => Index / 2;
            private float Sign => (Index & 1) == 0 ? 1.0f : -1.0f;

            public override Transform Transform
            {
                get
                {
                    Transform transform = Node.Transform;
                    Float3 local = Float3.Zero;
                    local[Axis] = Sign * Node.Volume.BoxSize[Axis] * 0.5f;
                    return new Transform(transform.LocalToWorld(local), transform.Orientation);
                }
                set => Resize(Node.Transform, Node.Volume.BoxSize, value.Translation - Transform.Translation);
            }

            public override void UpdateSelection(EditorGizmoViewport viewport)
            {
                if (!Node.CanPick(viewport))
                {
                    Editor.Instance.Scene.Select(Node);
                }
            }

            public override void OnStartTransforming()
            {
                m_StartTransform = Node.Volume.Transform;
                m_StartLocalPosition = Node.Volume.LocalPosition;
                m_StartSize = Node.Volume.BoxSize;
            }

            public override void ApplyTransform(Transform start, Transform value, bool lastInSelection)
            {
                Resize(m_StartTransform, m_StartSize, value.Translation - start.Translation);
            }

            public override IUndoAction OnEndTransforming(bool cancelled)
            {
                PostFxVolume volume = Node.Volume;
                if (volume == null || (volume.BoxSize == m_StartSize && volume.LocalPosition == m_StartLocalPosition))
                {
                    return null;
                }
                if (cancelled)
                {
                    volume.BoxSize = m_StartSize;
                    volume.LocalPosition = m_StartLocalPosition;
                    return null;
                }
                return new TransformObjectsAction(volume, m_StartLocalPosition, m_StartSize);
            }

            private void Resize(Transform start, Float3 size, Float3 delta)
            {
                float scale = Sign * start.Scale[Axis];
                if (Mathf.Abs(scale) < 0.000001f)
                {
                    return;
                }
                Float3 normal = Axis == 0 ? start.Right : Axis == 1 ? start.Up : start.Forward;
                float initial = size[Axis];
                size[Axis] = Mathf.Max(0.0f, initial + Float3.Dot(delta, normal) / scale);
                // Shift by half the clamped displacement so the opposite face stays fixed.
                if (Node.Volume.BoxSize != size)
                {
                    Node.Volume.BoxSize = size;
                    Node.Volume.Position = start.Translation + normal * ((size[Axis] - initial) * scale * 0.5f);
                }
            }
        }
    }
}
