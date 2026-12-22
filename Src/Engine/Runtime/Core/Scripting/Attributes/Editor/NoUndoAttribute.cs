using System;

namespace SE
{
    /// <summary>Excludes a field or property from editor undo snapshots.</summary>
    [Serializable]
    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
    public sealed class NoUndoAttribute : Attribute
    {
    }
}
