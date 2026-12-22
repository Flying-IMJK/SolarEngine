using System;
using System.Collections.Generic;


namespace SE.Editor.History
{
    internal sealed class UndoActionObject : IUndoAction
    {
        private readonly Guid m_Id;
        private readonly Type m_Type;
        private object m_Managed;
        private readonly List<MemberComparison> m_Changes;
        public string ActionString { get; }

        public UndoActionObject(object target, string name, List<MemberComparison> changes)
        {
            ActionString = name;
            m_Changes = changes;
            m_Type = target.GetType();
            if (target is SE.Object native)
            {
                m_Id = native.ID;
            }
            else
            {
                m_Managed = target;
            }
        }

        internal object Resolve()
        {
            if (m_Managed != null)
            {
                return m_Managed;
            }
            Guid id = m_Id;
            return SE.Object.TryFind(ref id, m_Type);
        }

        public void Do()
        {
            object target = Resolve();
            foreach (MemberComparison change in m_Changes)
            {
                change.Path.SetValue(target, change.After.Read());
            }
        }

        public void Undo()
        {
            object target = Resolve();
            for (int i = m_Changes.Count - 1; i >= 0; i--)
            {
                MemberComparison change = m_Changes[i];
                change.Path.SetValue(target, change.Before.Read());
            }
        }

        public void Dispose()
        {
            m_Changes.Clear();
            m_Managed = null;
        }
    }
}
