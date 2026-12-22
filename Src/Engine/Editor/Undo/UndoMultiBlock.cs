using System.Collections.Generic;
using System.Linq;

namespace SE.Editor
{
    /// <summary>Captures the initial selection and commits all changed objects as a single history step.</summary>
    public sealed class UndoMultiBlock : UndoBlock
    {
        public UndoMultiBlock(Undo undo, IEnumerable<object> snapshotInstances, string actionString,
                              IUndoAction customActionBefore = null, IUndoAction customActionAfter = null)
            : base(undo, snapshotInstances.ToArray(), actionString, customActionBefore, customActionAfter)
        {
        }
    }
}
