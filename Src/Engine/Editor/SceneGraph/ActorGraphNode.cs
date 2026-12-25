using System;
using System.Collections.Generic;
using System.Linq;
using SE.Editor.GUI;

namespace SE.Editor.SceneGraph
{
    /// <summary>
    /// Scene graph node backed by a native Runtime actor.
    /// </summary>
    public class ActorGraphNode : ScenesGraphNode
    {
        private SE.Actor m_Actor;
        private readonly ActorTreeNode m_TreeNode;
        private bool m_IsTreeNodeLinked;
        private Transform m_StartLocal;

        public ActorGraphNode(ScenesGraphFactory factory, SE.Actor actor) : this(factory, actor, actor.SceneObjectId,
                new ActorTreeNode())
        {
        }

        internal ActorGraphNode(ScenesGraphFactory factory, SE.Actor actor, Guid id)
            : this(factory, actor, id, new ActorTreeNode())
        {
        }

        protected ActorGraphNode(ScenesGraphFactory factory, SE.Actor actor, Guid id, ActorTreeNode treeNode)
            : base(factory, id)
        {
            m_Actor = actor;
            m_TreeNode = treeNode;
        }

        public SE.Actor Actor => m_Actor;
        public override bool CanDelete => !IsDisposed && m_Actor != null && m_Actor.Scene != null;
        public override bool CanDuplicate => !IsDisposed && m_Actor != null && m_Actor.Scene != null;
        public override bool CanCopyPaste => !IsDisposed && m_Actor != null && m_Actor.Scene != null;
        public override bool CanDrag => !IsDisposed && m_Actor != null && m_Actor.Scene != null && !m_Actor.HasPrefabLink;
        public override Transform Transform
        {
            get => m_Actor != null ? m_Actor.Transform : SE.Transform.Identity;
            set
            {
                if (m_Actor != null)
                {
                    m_Actor.Transform = value;
                }
            }
        }

        public override void OnStartTransforming()
        {
            m_StartLocal = Actor.LocalTransform;
        }

        public override IUndoAction OnEndTransforming(bool cancelled)
        {
            if (Actor == null || Actor.LocalTransform == m_StartLocal)
            {
                return null;
            }
            if (cancelled)
            {
                Actor.LocalTransform = m_StartLocal;
                return null;
            }
            return new TransformObjectsAction(Actor, m_StartLocal);
        }

        public virtual bool CanPick(EditorGizmoViewport viewport) => !IsDisposed && Actor != null;

        internal ActorChildNode PickControl(EditorGizmoViewport viewport, Ray ray, out float closest)
        {
            closest = float.MaxValue;
            if (ActorChildNodes.Count == 0 || !CanPick(viewport))
            {
                return null;
            }

            ActorChildNode hit = null;
            foreach (ActorChildNode child in ActorChildNodes)
            {
                if (child.IsDisposed || !child.CanBeSelectedDirectly)
                {
                    continue;
                }
                float distance = child.RayCastSelf(viewport, ray);
                // Overlapping controls should keep the current selection under the pointer.
                if (distance >= 0.0f && (distance < closest || (distance == closest && Root.Selection.Contains(child))))
                {
                    hit = child;
                    closest = distance;
                }
            }
            return hit;
        }

        public virtual void OnViewportContextMenu(EditorGizmoViewport viewport)
        {
        }

        public ActorTreeNode TreeNode => m_TreeNode;
        public List<ActorChildNode> ActorChildNodes { get; } = new();

        public override string Name => m_Actor?.Name ?? string.Empty;

        public override SceneGraphNode ParentScene
        {
            get
            {
                SE.Scene scene = m_Actor?.Scene;
                return scene != null ? Factory.FindNode(scene.SceneObjectId) as SceneGraphNode : null;
            }
        }

        public ActorGraphNode Find(SE.Actor actor)
        {
            ArgumentNullException.ThrowIfNull(actor);
            if (ReferenceEquals(m_Actor, actor) || m_Actor?.SceneObjectId == actor.SceneObjectId)
            {
                return this;
            }

            foreach (ScenesGraphNode child in ChildNodes)
            {
                if (child is ActorGraphNode actorNode)
                {
                    ActorGraphNode result = actorNode.Find(actor);
                    if (result != null)
                    {
                        return result;
                    }
                }
            }

            return null;
        }

        public ActorChildNode AddChildNode(ActorChildNode node)
        {
            ArgumentNullException.ThrowIfNull(node);
            ActorChildNodes.Add(node);
            node.ParentNode = this;
            return node;
        }

        public void DisposeChildNodes()
        {
            ActorChildNode[] childNodes = ActorChildNodes.ToArray();
            foreach (ActorChildNode child in childNodes)
            {
                child.Dispose();
            }
            ActorChildNodes.Clear();
        }

        public ActorGraphNode FindChildActor(SE.Actor actor)
        {
            ArgumentNullException.ThrowIfNull(actor);
            foreach (ScenesGraphNode child in ChildNodes)
            {
                if (child is ActorGraphNode node &&
                    (ReferenceEquals(node.Actor, actor) || node.Actor?.SceneObjectId == actor.SceneObjectId))
                {
                    return node;
                }
            }

            return null;
        }

        internal static float PickSegment(EditorGizmoViewport viewport, Ray ray, Float3 a, Float3 b, float radius, out float fraction)
        {
            fraction = 0.0f;
            float startFraction = 0.0f;
            float endFraction = 1.0f;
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
                startFraction = (start - za) / (zb - za);
                endFraction = (end - za) / (zb - za);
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
            float pixel = viewport.OrthographicScale;
            float wa = 1.0f;
            float wb = 1.0f;
            if (!viewport.UseOrthographicProjection)
            {
                pixel = 2.0f * Mathf.Tan(viewport.FieldOfView * Mathf.DegreesToRadians * 0.5f) / viewport.Height;
                wa = za;
                wb = zb;
            }
            Float3 p = (a - ray.GetPoint(ta)) / (pixel * wa);
            Float3 q = (b - ray.GetPoint(tb)) / (pixel * wb);
            Float3 edge = q - p;
            float t = 0.0f;
            if (edge.LengthSquared > 0.000001f)
            {
                t = Mathf.Clamp(-Float3.Dot(p, edge) / edge.LengthSquared, 0.0f, 1.0f);
            }
            else if (tb < ta)
            {
                t = 1.0f;
            }
            if ((p + edge * t).LengthSquared > radius * radius)
            {
                return -1.0f;
            }
            // Undo perspective division before comparing with native model intersections.
            t = t * wa / ((1.0f - t) * wb + t * wa);
            fraction = startFraction + t * (endFraction - startFraction);
            return Mathf.Max(0.0f, ta + (tb - ta) * t);
        }

        public override float RayCastSelf(EditorGizmoViewport viewport, Ray ray)
        {
            return m_Actor != null ? GizmoRenderer.RayCast(m_Actor, ray) : -1.0f;
        }

        public override SE.Object GetEditableObject()
        {
            return m_Actor;
        }

        public void LinkTreeNode()
        {
            if (m_IsTreeNodeLinked)
            {
                return;
            }

            m_IsTreeNodeLinked = true;
            m_TreeNode.LinkNode(this);
        }

        internal void RefreshActor(SE.Actor actor)
        {
            m_Actor = actor ?? throw new ArgumentNullException(nameof(actor));
            m_TreeNode.UpdateText();
        }

        protected override void OnParentChanged()
        {
            m_TreeNode.OnParentChanged(m_Actor, ParentNode as ActorGraphNode);
        }

        public override void Dispose()
        {
            if (IsDisposed)
            {
                return;
            }

            m_TreeNode.Parent = null;

            m_TreeNode.Dispose();
            DisposeChildNodes();
            base.Dispose();
        }

        public override void OnDispose()
        {
            if (IsDisposed)
            {
                return;
            }

            ActorChildNodes.Clear();
            m_Actor = null;
            base.OnDispose();
        }
    }
}
