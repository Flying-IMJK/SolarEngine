using System;

namespace SE
{
    /// <summary>
    /// Adds an actor type to the scene hierarchy's Create menu.
    /// Use '/' to separate submenu names in the path.
    /// </summary>
    [AttributeUsage(AttributeTargets.Class, Inherited = false)]
    public sealed class CreateMenusAttribute : Attribute
    {
        public string Path { get; }

        public CreateMenusAttribute(string path)
        {
            Path = path;
        }
    }
}
