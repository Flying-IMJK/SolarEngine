using System;
using System.Collections.Generic;

namespace SE.Editor.SceneGraph
{
    /// <summary>
    /// Base class for special actor sub-nodes such as mesh parts and link points.
    /// </summary>
    public abstract class ActorChildNode : ScenesGraphNode
    {
        protected ActorChildNode(ActorGraphNode node, Guid id, int index)
            : base(node?.Factory ?? throw new ArgumentNullException(nameof(node)), id)
        {
            Index = index;
        }

        public int Index { get; }
        public override bool CanDelete => false;
        public override bool CanDuplicate => false;
        public override bool CanCopyPaste => false;
        public override bool CanDrag => false;
        public virtual bool CanBeSelectedDirectly => false;

        public virtual BoundingBox FocusBounds => ((ActorGraphNode)ParentNode).Actor.Box;

        public override float RayCastSelf(EditorGizmoViewport viewport, Ray ray)
        {
            Float3 position = Transform.Translation;
            return ActorGraphNode.PickSegment(viewport, ray, position, position, 7.0f, out _);
        }

        public virtual void OnControlPressed(EditorGizmoViewport viewport)
        {
            viewport.Select(new List<ScenesGraphNode> { this });
            viewport.TransformGizmo.StartTransforming(fromControlPoint: true);
        }

        public virtual void UpdateSelection(EditorGizmoViewport viewport)
        {
        }

        public virtual void Delete()
        {
        }

        public virtual void Duplicate()
        {
        }

        public override string Name => $"{ParentNode?.Name ?? string.Empty}.{Index}";

        public override Transform Transform
        {
            get => ParentNode?.Transform ?? SE.Transform.Identity;
            set
            {
                if (ParentNode != null)
                {
                    ParentNode.Transform = value;
                }
            }
        }

        public override int OrderInParent
        {
            get => Index;
            set { }
        }

        public override void Dispose()
        {
            if (ParentNode is ActorGraphNode parentActorNode)
            {
                parentActorNode.ActorChildNodes.Remove(this);
            }

            base.Dispose();
        }
    }

    /// <summary>
    /// Typed actor child node that releases its actor-node reference on disposal.
    /// </summary>
    public abstract class ActorChildNode<T> : ActorChildNode where T : ActorGraphNode
    {
        protected T Node;

        protected ActorChildNode(T node, Guid id, int index)
            : base(node, id, index)
        {
            Node = node;
        }

        public override void OnDispose()
        {
            Node = null;
            base.OnDispose();
        }
    }
}
