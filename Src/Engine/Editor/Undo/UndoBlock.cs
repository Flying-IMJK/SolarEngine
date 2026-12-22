using System;

namespace SE.Editor
{
    /// <summary>Records one edit on disposal. Optional actions are owned by the scope until it ends.</summary>
    public class UndoBlock : IDisposable
    {
        private readonly Undo m_Undo;
        private readonly Undo.Recording m_Record;
        private readonly IUndoAction m_Before;
        private readonly IUndoAction m_After;
        private bool m_Ended;
        internal bool Changed { get; private set; }

        public UndoBlock(Undo undo, object snapshotInstance, string actionString, IUndoAction customActionBefore = null, IUndoAction customActionAfter = null)
        {
            m_Undo = undo;
            m_Record = undo?.BeginRecord(snapshotInstance, actionString, false);
            m_Before = customActionBefore;
            m_After = customActionAfter;
        }

        private protected UndoBlock(Undo undo, object[] targets, string name, IUndoAction before, IUndoAction after)
        {
            m_Undo = undo;
            m_Record = undo?.BeginRecord(targets, name, true);
            m_Before = before;
            m_After = after;
        }

        internal UndoBlock(Undo undo, Func<IUndoAction> finish)
        {
            m_Undo = undo;
            m_Record = undo?.BeginRecord(finish, null, false, finish);
        }

        public void Dispose()
        {
            if (m_Ended)
            {
                return;
            }
            m_Ended = true;
            if (m_Undo == null)
            {
                m_Before?.Dispose();
                m_After?.Dispose();
            }
            else
            {
                Changed = m_Undo.EndRecord(m_Record, m_Before, m_After);
            }
        }
    }
}
