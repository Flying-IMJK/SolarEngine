using System;
using System.Collections.Generic;
using System.Linq;
using SE.Editor.History;


namespace SE.Editor
{
    /// <summary>
    /// Owns the undo and redo history of an editing context.
    /// </summary>
    public class Undo : IDisposable
    {
        public delegate void UndoEventDelegate(IUndoAction action);

        internal sealed record Recording(object Key, string Name, ObjectSnapshot[] Snapshots, bool Multiple, Func<IUndoAction> Finish = null);

        private readonly List<Recording> m_Records = new();
        private bool m_Enabled = true;

        public HistoryStack UndoOperationsStack { get; }
        public event UndoEventDelegate ActionDone;
        public event UndoEventDelegate UndoDone;
        public event UndoEventDelegate RedoDone;

        // Invalidates cached history rows, including after a same-length branch replacement.
        internal int Version { get; private set; }

        public Undo(int capacity = 1000)
        {
            UndoOperationsStack = new HistoryStack(capacity);
        }

        public virtual bool Enabled
        {
            get => m_Enabled;
            set
            {
                if (m_Enabled != value)
                {
                    m_Enabled = value;
                    Version++;
                }
            }
        }

        public int Capacity
        {
            get => UndoOperationsStack.HistoryActionsLimit;
            set
            {
                UndoOperationsStack.HistoryActionsLimit = value;
                Version++;
            }
        }

        public int Position => UndoOperationsStack.HistoryCount;
        public int Count => Position + UndoOperationsStack.ReverseCount;
        public bool CanUndo => UndoOperationsStack.HistoryCount > 0;
        public bool CanRedo => UndoOperationsStack.ReverseCount > 0;
        public string GetName(int index) => UndoOperationsStack.GetAction(index).ActionString;

        /// <summary>Starts tracking changes to one instance. Pair with RecordEnd on this context.</summary>
        public bool RecordBegin(object snapshotInstance, string actionString)
        {
            return BeginRecord(snapshotInstance, actionString, false) != null;
        }

        /// <summary>Records each distinct target once. Pass the same array to RecordMultiEnd.</summary>
        public bool RecordMultiBegin(object[] snapshotInstances, string actionString)
        {
            return BeginRecord(snapshotInstances, actionString, true) != null;
        }

        internal Recording BeginRecord(object key, string name, bool multiple, Func<IUndoAction> finish = null)
        {
            ArgumentNullException.ThrowIfNull(key);
            if (!Enabled)
            {
                return null;
            }

            ObjectSnapshot[] snapshots;
            if (finish != null)
            {
                // Material and model edits capture native data through their dedicated actions.
                snapshots = Array.Empty<ObjectSnapshot>();
            }
            else if (multiple)
            {
                snapshots = ((object[])key).Distinct(ReferenceEqualityComparer.Instance)
                    .Select(target => new ObjectSnapshot(target)).ToArray();
            }
            else
            {
                snapshots = new[] { new ObjectSnapshot(key) };
            }

            Recording record = new(key, name, snapshots, multiple, finish);
            m_Records.Add(record);
            return record;
        }

        /// <summary>Commits the matching record or the latest single record. Takes ownership of both optional actions.</summary>
        public bool RecordEnd(object snapshotInstance = null, IUndoAction customActionBefore = null, IUndoAction customActionAfter = null)
        {
            Recording record = m_Records.FindLast(item => !item.Multiple && item.Finish == null && (snapshotInstance == null || ReferenceEquals(item.Key, snapshotInstance)));
            return EndRecord(record, customActionBefore, customActionAfter);
        }

        /// <summary>Commits all changes as one step. No changes leave the current redo branch intact.</summary>
        public bool RecordMultiEnd(object[] snapshotInstances = null, IUndoAction customActionBefore = null, IUndoAction customActionAfter = null)
        {
            Recording record = m_Records.FindLast(item => item.Multiple && (snapshotInstances == null || ReferenceEquals(item.Key, snapshotInstances)));
            return EndRecord(record, customActionBefore, customActionAfter);
        }

        internal bool EndRecord(Recording record, IUndoAction before, IUndoAction after)
        {
            // A disposed scope from before Clear must not close a newer edit of the same object.
            int index = m_Records.FindLastIndex(item => ReferenceEquals(item, record));
            if (index < 0)
            {
                before?.Dispose();
                after?.Dispose();
                return false;
            }

            m_Records.RemoveAt(index);
            if (!Enabled)
            {
                before?.Dispose();
                after?.Dispose();
                return false;
            }
            if (record.Finish != null)
            {
                IUndoAction result = record.Finish();
                if (result == null)
                {
                    return false;
                }
                AddAction(result);
                return true;
            }

            List<IUndoAction> actions = new();
            try
            {
                foreach (ObjectSnapshot snapshot in record.Snapshots)
                {
                    List<MemberComparison> changes = snapshot.Compare();
                    if (changes.Count != 0)
                    {
                        actions.Add(new UndoActionObject(snapshot.Target, record.Name, changes));
                    }
                }
            }
            catch
            {
                foreach (IUndoAction action in actions)
                {
                    action.Dispose();
                }
                before?.Dispose();
                after?.Dispose();
                throw;
            }
            if (actions.Count == 0)
            {
                before?.Dispose();
                after?.Dispose();
                return false;
            }
            if (before != null)
            {
                actions.Insert(0, before);
            }
            if (after != null)
            {
                actions.Add(after);
            }
            if (actions.Count == 1)
            {
                AddAction(actions[0]);
            }
            else
            {
                AddAction(new MultiUndoAction(record.Name, actions));
            }
            return true;
        }

        /// <summary>Runs the edit even when history is disabled. A throwing edit leaves no open recording.</summary>
        public void RecordAction(object snapshotInstance, string actionString, Action actionsToSave)
        {
            ArgumentNullException.ThrowIfNull(actionsToSave);
            Recording record = BeginRecord(snapshotInstance, actionString, false);
            if (record == null)
            {
                actionsToSave();
                return;
            }
            try
            {
                actionsToSave();
            }
            catch
            {
                m_Records.Remove(record);
                throw;
            }
            EndRecord(record, null, null);
        }

        public void RecordAction<T>(T snapshotInstance, string actionString, Action<T> actionsToSave) where T : class
        {
            ArgumentNullException.ThrowIfNull(actionsToSave);
            RecordAction(snapshotInstance, actionString, () => actionsToSave(snapshotInstance));
        }

        /// <summary>Records an action that has already been performed.</summary>
        public void AddAction(IUndoAction action)
        {
            ArgumentNullException.ThrowIfNull(action);
            if (!Enabled)
            {
                return;
            }
            UndoOperationsStack.Push(action);
            Version++;
            OnAction(action);
        }

        public void PerformUndo()
        {
            if (!Enabled || !CanUndo)
            {
                return;
            }
            IUndoAction action = (IUndoAction)UndoOperationsStack.PopHistory();
            Version++;
            action.Undo();
            OnUndo(action);
        }

        public void PerformRedo()
        {
            if (!Enabled || !CanRedo)
            {
                return;
            }
            IUndoAction action = (IUndoAction)UndoOperationsStack.PopReverse();
            Version++;
            action.Do();
            OnRedo(action);
        }

        protected virtual void OnAction(IUndoAction action) => ActionDone?.Invoke(action);
        protected virtual void OnUndo(IUndoAction action) => UndoDone?.Invoke(action);
        protected virtual void OnRedo(IUndoAction action) => RedoDone?.Invoke(action);

        public bool JumpTo(int position)
        {
            if (!Enabled || position < 0 || position > Count)
            {
                return false;
            }
            int start = Position;
            for (int i = start; i > position; i--)
            {
                PerformUndo();
            }
            for (int i = start; i < position; i++)
            {
                PerformRedo();
            }
            return Position == position;
        }

        public void Clear()
        {
            m_Records.Clear();
            UndoOperationsStack.Clear();
            Version++;
        }

        public void Dispose()
        {
            ActionDone = null;
            UndoDone = null;
            RedoDone = null;
            Clear();
        }
    }
}
