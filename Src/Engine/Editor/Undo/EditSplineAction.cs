using System;
using SE.Editor.SceneGraph;

namespace SE.Editor
{
    internal sealed class EditSplineAction : IUndoAction, ISceneEditAction
    {
        private readonly Guid m_Id;
        private readonly SplinePoint[] m_Before;
        private readonly SplinePoint[] m_After;
        private readonly int[] m_BeforeSelection;
        private readonly int[] m_AfterSelection;

        public string ActionString => "Edit Spline";

        public EditSplineAction(SplineGraphNode node, SplinePoint[] before, int[] selection)
        {
            m_Id = node.Spline.SceneObjectId;
            // Each update replaces the node's managed snapshot. Never hold a native pointer or point node.
            m_Before = before;
            m_After = node.Points;
            m_BeforeSelection = selection;
            m_AfterSelection = node.SelectedIndices();
        }

        public void MarkSceneEdited(SceneModule sceneModule)
        {
            sceneModule.MarkSceneEdited(sceneModule.GetActorNode(m_Id)?.ParentScene);
        }

        public void Do() => Restore(m_After, m_AfterSelection);
        public void Undo() => Restore(m_Before, m_BeforeSelection);

        private void Restore(SplinePoint[] points, int[] selection)
        {
            if (Editor.Instance.Scene.GetActorNode(m_Id) is not SplineGraphNode node || node.Spline == null)
            {
                throw new InvalidOperationException($"Cannot restore missing spline {m_Id}.");
            }
            node.Spline.Points = points;
            node.SelectPoints(selection);
        }

        public void Dispose() { }
    }
}
