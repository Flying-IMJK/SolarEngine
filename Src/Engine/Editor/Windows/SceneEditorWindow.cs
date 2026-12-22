using SE.GUI;

namespace SE.Editor
{
    /// <summary>
    /// Base type for windows that consume the managed scene and selection model.
    /// </summary>
    public abstract class SceneEditorWindow : EditorWindow
    {
        public override Undo Undo => Editor.Undo;

        internal override Undo PrepareUndo()
        {
            Editor.Scene.FinishEditing();
            return Undo;
        }

        protected SceneEditorWindow(Editor editor) : base(editor, true)
        {

        }
    }
}
