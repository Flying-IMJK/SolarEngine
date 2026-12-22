using System;

namespace SE.Editor.History
{
    /// <summary>Owned by the history until discarded, evicted or cleared.</summary>
    public interface IHistoryAction : IDisposable
    {
        string ActionString { get; }
    }
}
