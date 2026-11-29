using System;
using SE.Editor.GUI;

namespace SE.Editor
{
    public sealed class ShaderOperate : BinaryAssetOperate
    {
        public override string Name => "Shader";
        public override string FileExtension => "sge";
        public override Type AssetTypeId => typeof(Shader);
        public override Color AccentColor => Color.FromRGB(0x825AC8);
        public override bool CanReimport(ContentItem item) => item is BinaryAssetItem;

        public override AssetItem ConstructItem(string path, Type typeId, Guid id)
        {
            return new ShaderAssetItem(path, id, typeId);
        }

        public override void Open(ContentItem item)
        {
            if (item is not AssetItem asset)
            {
                return;
            }
            Editor editor = Editor.Instance;
            foreach (EditorWindow window in editor.Windows.Windows)
            {
                if (window.IsEditingItem(item))
                {
                    window.FocusOrShow();
                    return;
                }
            }
            new ShaderWindow(editor, asset).Show(DockState.DockFill, editor.Windows.EditScene);
        }
    }
}
