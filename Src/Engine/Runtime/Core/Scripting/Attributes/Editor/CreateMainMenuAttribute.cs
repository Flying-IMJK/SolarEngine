using System;

namespace SE.Editor
{
    /// <summary>
    /// Registers a static void command or a static void method taking a ContextMenu
    /// to populate a submenu when it opens. Separate path components with '/'.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method, Inherited = false)]
    public sealed class CreateMainMenuAttribute : Attribute
    {
        public string Path { get; }
        public int Order { get; }
        public string Group { get; set; }
        public string Icon { get; set; }
        public string Shortcut { get; set; } = string.Empty;

        public CreateMainMenuAttribute(string path, int order = 0)
        {
            Path = path;
            Order = order;
        }
    }
}
