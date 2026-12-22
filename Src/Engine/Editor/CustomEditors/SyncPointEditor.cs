using System;
using SE.GUI;

namespace SE.Editor
{
    [HideInEditor]
    public class SyncPointEditor : CustomEditor
    {
        protected bool m_IsDirty;
        protected object m_SetValueToken;
        private CustomEditor m_Source;
        private UndoBlock m_Record;
        private bool m_EndPending;

        public override void Initialize(LayoutElementsContainer layout) => m_IsDirty = false;

        internal override void RefreshInternal()
        {
            bool dirty = m_IsDirty;
            m_IsDirty = false;
            Undo undo = Presenter.Undo;
            if (dirty && undo != null && undo.Enabled && m_Record == null)
            {
                string name = "Edit " + (m_Source?.Values.Info?.Name ?? "properties");
                for (CustomEditor source = m_Source; source != null && source != this; source = source.ParentEditor)
                {
                    m_Record = source.Values.BeginUndo(undo);
                    if (m_Record != null)
                    {
                        break;
                    }
                }
                m_Record ??= Presenter.BeginUndo?.Invoke() ?? new UndoMultiBlock(undo, Presenter.GetUndoObjects?.Invoke() ?? Presenter.Selection, name);
            }
            try
            {
                Refresh();
            }
            finally
            {
                if (m_Record != null && (m_SetValueToken == null || m_EndPending))
                {
                    EndRecord();
                }
                else if (dirty && m_Record == null)
                {
                    OnModified();
                }
            }
        }

        public override void Refresh()
        {
            base.Refresh();
            for (int i = 0; i < ChildrenEditors.Count; i++)
            {
                ChildrenEditors[i].RefreshInternal();
            }
        }

        protected virtual void OnModified() => Presenter.OnModified();

        protected override bool OnDirty(CustomEditor editor, object value, object token = null)
        {
            if (m_EndPending || editor != m_Source || token != m_SetValueToken)
            {
                FinishEditing();
            }
            m_Source = editor;
            m_SetValueToken = token;
            m_IsDirty = true;
            return true;
        }

        protected override void ClearToken()
        {
            // A mouse release can precede the last deferred Values.Set call.
            if (m_IsDirty)
            {
                m_EndPending = true;
                return;
            }
            EndRecord();
        }

        internal void FinishEditing()
        {
            if (m_IsDirty)
            {
                RefreshInternal();
            }
            EndRecord();
        }

        private void EndRecord()
        {
            UndoBlock record = m_Record;
            m_Source = null;
            m_SetValueToken = null;
            m_Record = null;
            m_EndPending = false;
            if (record != null)
            {
                record.Dispose();
                if (record.Changed)
                {
                    OnModified();
                }
            }
        }

        protected override void Deinitialize()
        {
            EndRecord();
            m_IsDirty = false;
            base.Deinitialize();
        }
    }
}
