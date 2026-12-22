using System;
using System.Collections.Generic;

namespace SE.Editor
{
    public sealed class MultiUndoAction : IUndoAction
    {
        private readonly IUndoAction[] m_Actions;
        internal IReadOnlyList<IUndoAction> Actions => m_Actions;
        public string ActionString { get; }

        public MultiUndoAction(string name, List<IUndoAction> actions)
        {
            if (actions.Count == 0)
            {
                throw new ArgumentException("An edit must contain at least one action.", nameof(actions));
            }
            m_Actions = actions.ToArray();
            ActionString = name;
        }

        public void Do()
        {
            foreach (IUndoAction action in m_Actions)
            {
                action.Do();
            }
        }

        public void Undo()
        {
            for (int i = m_Actions.Length - 1; i >= 0; i--)
            {
                m_Actions[i].Undo();
            }
        }

        public void Dispose()
        {
            foreach (IUndoAction action in m_Actions)
            {
                action.Dispose();
            }
        }
    }
}
