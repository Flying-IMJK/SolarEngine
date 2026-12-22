using System;

namespace SE.Editor.History
{
    /// <summary>Stores completed and reversed actions, with the next action on top of each buffer.</summary>
    public sealed class HistoryStack
    {
        private sealed class Buffer
        {
            private IHistoryAction[] m_Items;
            private int m_First;

            public int Count { get; private set; }
            public int Capacity => m_Items.Length;

            public Buffer(int capacity)
            {
                m_Items = new IHistoryAction[capacity];
            }

            // Index zero is the oldest entry. Pop always takes the newest.
            public IHistoryAction this[int index]
            {
                get
                {
                    ArgumentOutOfRangeException.ThrowIfNegative(index);
                    ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(index, Count);
                    return m_Items[(m_First + index) % Capacity];
                }
            }

            public void Push(IHistoryAction action)
            {
                if (Count == Capacity)
                {
                    m_Items[m_First].Dispose();
                    m_Items[m_First] = action;
                    m_First = (m_First + 1) % Capacity;
                    return;
                }
                m_Items[(m_First + Count) % Capacity] = action;
                Count++;
            }

            public IHistoryAction Pop()
            {
                int index = (m_First + Count - 1) % Capacity;
                IHistoryAction action = m_Items[index];
                m_Items[index] = null;
                Count--;
                return action;
            }

            public void Resize(int capacity, int keep)
            {
                IHistoryAction[] items = new IHistoryAction[capacity];
                int discarded = Count - keep;
                for (int i = 0; i < discarded; i++)
                {
                    this[i].Dispose();
                }
                for (int i = discarded; i < Count; i++)
                {
                    items[i - discarded] = this[i];
                }
                Count -= discarded;
                m_First = 0;
                m_Items = items;
            }

            public void Clear()
            {
                while (Count > 0)
                {
                    Pop().Dispose();
                }
                m_First = 0;
            }
        }

        private readonly Buffer m_History;
        private readonly Buffer m_Reverse;

        public HistoryStack(int capacity = 1000)
        {
            ArgumentOutOfRangeException.ThrowIfNegativeOrZero(capacity);
            m_History = new Buffer(capacity);
            m_Reverse = new Buffer(capacity);
        }

        public int HistoryCount => m_History.Count;
        public int ReverseCount => m_Reverse.Count;

        /// <summary>Shrinking keeps recent edits first, then the nearest redo entries.</summary>
        public int HistoryActionsLimit
        {
            get => m_History.Capacity;
            internal set
            {
                ArgumentOutOfRangeException.ThrowIfNegativeOrZero(value);
                if (value != m_History.Capacity)
                {
                    // A move between buffers must never evict an entry during a history jump.
                    int keep = Math.Min(value, HistoryCount);
                    m_History.Resize(value, keep);
                    m_Reverse.Resize(value, Math.Min(value - keep, ReverseCount));
                }
            }
        }

        public IHistoryAction PeekHistory()
        {
            if (HistoryCount == 0)
            {
                return null;
            }
            return m_History[HistoryCount - 1];
        }

        public IHistoryAction PeekReverse()
        {
            if (ReverseCount == 0)
            {
                return null;
            }
            return m_Reverse[ReverseCount - 1];
        }

        internal IHistoryAction GetAction(int index)
        {
            if (index < HistoryCount)
            {
                return m_History[index];
            }
            return m_Reverse[HistoryCount + ReverseCount - 1 - index];
        }

        internal void Push(IHistoryAction action)
        {
            m_Reverse.Clear();
            m_History.Push(action);
        }

        internal IHistoryAction PopHistory()
        {
            IHistoryAction action = m_History.Pop();
            m_Reverse.Push(action);
            return action;
        }

        internal IHistoryAction PopReverse()
        {
            IHistoryAction action = m_Reverse.Pop();
            m_History.Push(action);
            return action;
        }

        internal void Clear()
        {
            m_History.Clear();
            m_Reverse.Clear();
        }
    }
}
