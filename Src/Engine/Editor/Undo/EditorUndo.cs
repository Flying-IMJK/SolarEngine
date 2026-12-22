using SE.Editor.History;

namespace SE.Editor
{
    /// <summary>Shared scene history owned by the editor.</summary>
    public sealed class EditorUndo : Undo
    {
        private readonly Editor m_Editor;

        internal EditorUndo(Editor editor) : base(500)
        {
            m_Editor = editor;
        }

        protected override void OnAction(IUndoAction action)
        {
            CheckSceneEdited(action);
            base.OnAction(action);
        }

        protected override void OnUndo(IUndoAction action)
        {
            CheckSceneEdited(action);
            base.OnUndo(action);
        }

        protected override void OnRedo(IUndoAction action)
        {
            CheckSceneEdited(action);
            base.OnRedo(action);
        }

        private void CheckSceneEdited(IUndoAction action)
        {
            if (action is ISceneEditAction edit)
            {
                edit.MarkSceneEdited(m_Editor.Scene);
            }
            else if (action is UndoActionObject snapshot)
            {
                object target = snapshot.Resolve();
                if (target is Scene scene)
                {
                    m_Editor.Scene.MarkSceneEdited(scene);
                }
                else if (target is Actor actor)
                {
                    m_Editor.Scene.MarkSceneEdited(actor.Scene);
                }
            }
            else if (action is MultiUndoAction group)
            {
                foreach (IUndoAction child in group.Actions)
                {
                    CheckSceneEdited(child);
                }
            }
        }
    }
}
