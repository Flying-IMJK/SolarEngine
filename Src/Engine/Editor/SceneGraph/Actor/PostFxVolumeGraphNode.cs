using System;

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

        public bool CanPick(EditorGizmoViewport viewport)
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
                float distance = PickSegment(viewport, ray, a, b, 4.0f);
                if (distance >= 0.0f && distance < closest)
                {
                    closest = distance;
                }
            }
        }

        private static float PickSegment(EditorGizmoViewport viewport, Ray ray, Float3 a, Float3 b, float radius)
        {
            Float3 forward = viewport.ViewDirection;
            float near = viewport.NearPlane;
            float far = viewport.FarPlane;
            float za = Float3.Dot(a - viewport.ViewPosition, forward);
            float zb = Float3.Dot(b - viewport.ViewPosition, forward);
            if ((za < near && zb < near) || (za > far && zb > far))
            {
                return -1.0f;
            }
            if (za != zb)
            {
                Float3 slope = (b - a) / (zb - za);
                float start = Mathf.Clamp(za, near, far);
                float end = Mathf.Clamp(zb, near, far);
                a += slope * (start - za);
                b += slope * (end - zb);
                za = start;
                zb = end;
            }

            // Compare offsets from the mouse ray in the view plane, in pixels.
            float cosine = Float3.Dot(ray.Direction, forward);
            if (cosine <= 0.0f)
            {
                return -1.0f;
            }
            float ta = Float3.Dot(a - ray.Position, forward) / cosine;
            float tb = Float3.Dot(b - ray.Position, forward) / cosine;
            float pixel = viewport.UseOrthographicProjection ? viewport.OrthographicScale :
                2.0f * Mathf.Tan(viewport.FieldOfView * Mathf.DegreesToRadians * 0.5f) / viewport.Height;
            float wa = viewport.UseOrthographicProjection ? 1.0f : za;
            float wb = viewport.UseOrthographicProjection ? 1.0f : zb;
            Float3 p = (a - ray.GetPoint(ta)) / (pixel * wa);
            Float3 q = (b - ray.GetPoint(tb)) / (pixel * wb);
            Float3 edge = q - p;
            float t = edge.LengthSquared > 0.000001f ? Mathf.Clamp(-Float3.Dot(p, edge) / edge.LengthSquared, 0.0f, 1.0f)
                : ta < tb ? 0.0f : 1.0f;
            if ((p + edge * t).LengthSquared > radius * radius)
            {
                return -1.0f;
            }
            // Undo perspective division before comparing with native model intersections.
            t = t * wa / ((1.0f - t) * wb + t * wa);
            return Mathf.Max(0.0f, ta + (tb - ta) * t);
        }

        public sealed class FaceNode : ActorChildNode<PostFxVolumeGraphNode>
        {
            public FaceNode(PostFxVolumeGraphNode node, int index) : base(node, Guid.NewGuid(), index) { }

            public PostFxVolumeGraphNode Owner => Node;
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

            public float Pick(EditorGizmoViewport viewport, Ray ray)
            {
                Float3 center = Transform.Translation;
                return PickSegment(viewport, ray, center, center, 7.0f);
            }

            public void Resize(Transform start, Float3 size, Float3 delta)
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
