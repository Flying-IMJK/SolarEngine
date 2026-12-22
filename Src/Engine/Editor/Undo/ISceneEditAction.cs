namespace SE.Editor
{
    /// <summary>Marks the scenes affected by an edit, including both sides of a hierarchy move.</summary>
    public interface ISceneEditAction
    {
        void MarkSceneEdited(SceneModule sceneModule);
    }
}
