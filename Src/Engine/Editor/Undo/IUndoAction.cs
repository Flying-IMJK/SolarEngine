using SE.Editor.History;

namespace SE.Editor
{
    public interface IUndoAction : IHistoryAction
    {
        void Do();
        void Undo();
    }
}
