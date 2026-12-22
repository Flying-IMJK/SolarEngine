using System;

namespace SE.Editor
{
    internal sealed class TransformObjectsAction : IUndoAction, ISceneEditAction
    {
        private readonly Guid m_Id;
        private readonly Transform m_Before;
        private readonly Transform m_After;

        public TransformObjectsAction(Actor actor, Transform before)
        {
            m_Id = actor.SceneObjectId;
            m_Before = before;
            m_After = actor.LocalTransform;
        }

        private readonly Float3 m_BeforeSize;
        private readonly Float3 m_AfterSize;
        private readonly bool m_Resize;

        public TransformObjectsAction(PostFxVolume volume, Float3 position, Float3 size)
        {
            m_Id = volume.SceneObjectId;
            m_After = volume.LocalTransform;
            m_Before = m_After;
            m_Before.Translation = position;
            m_BeforeSize = size;
            m_AfterSize = volume.BoxSize;
            m_Resize = true;
            ActionString = "Resize PostFxVolume";
        }

        public string ActionString { get; } = "Transform Actor";

        public void MarkSceneEdited(SceneModule sceneModule)
        {
            sceneModule.MarkSceneEdited(sceneModule.GetActorNode(m_Id)?.ParentScene);
        }

        public void Do() => Restore(m_After, m_AfterSize);
        public void Undo() => Restore(m_Before, m_BeforeSize);

        private void Restore(Transform value, Float3 size)
        {
            SceneModule scene = Editor.Instance.Scene;
            Actor actor = scene.GetActorNode(m_Id)?.Actor;
            if (actor == null)
            {
                throw new InvalidOperationException($"Cannot restore transform of missing actor {m_Id}.");
            }
            if (m_Resize)
            {
                ((PostFxVolume)actor).BoxSize = size;
                actor.LocalPosition = value.Translation;
            }
            else
            {
                actor.LocalTransform = value;
            }
        }

        public void Dispose() { }
    }
}
