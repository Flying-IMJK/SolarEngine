using System;
using System.IO;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>Creates a persistent instance with all parameters inherited from its parent Material.</summary>
    public sealed class MaterialInstanceCreateDialog : Dialog
    {
        private readonly string m_OutputPath;
        private readonly AssetPicker m_Parent;
        private readonly TextBox m_Name;
        private readonly Label m_Status;
        private readonly Button m_Create;

        public MaterialInstanceCreateDialog(string outputPath, Guid parentMaterialID) : base("Create Material Instance")
        {
            m_OutputPath = outputPath;
            m_DialogSize = new Float2(480, 250);
            new Label(12, 8, 450, 24) { Text = "Parent Material", HorizontalAlignment = TextAlignment.Near, Parent = this };
            m_Parent = new AssetPicker(typeof(Material), new Float2(12, 40)) { Width = 450, Parent = this };
            m_Parent.Validator.UseAssetID = true;
            m_Parent.Validator.SelectedID = parentMaterialID;
            new Label(12, 116, 60, 24) { Text = "Name", HorizontalAlignment = TextAlignment.Near, Parent = this };
            m_Name = new TextBox(false, 80, 116, 382)
            {
                Height = 24,
                Text = Path.GetFileNameWithoutExtension(outputPath),
                Parent = this,
            };
            m_Create = new Button(310, 210, 75, 24) { Text = "Create", Parent = this, Enabled = parentMaterialID != Guid.Empty };
            m_Create.Clicked += OnSubmit;
            new Button(394, 210, 75, 24) { Text = "Cancel", Parent = this }.Clicked += OnCancel;
            m_Status = new Label(12, 150, 450, 50)
            {
                HorizontalAlignment = TextAlignment.Near,
                Wrapping = TextWrapping.WrapWords,
                Parent = this,
            };
            m_Parent.SelectedItemChanged += () => m_Create.Enabled = m_Parent.Validator.SelectedID != Guid.Empty;
        }

        public override void OnSubmit()
        {
            Guid parentMaterialID = m_Parent.Validator.SelectedID;
            if (parentMaterialID == Guid.Empty)
            {
                m_Status.Text = "Select a parent Material.";
                return;
            }
            string name = m_Name.Text.Trim();
            string extension = Path.GetExtension(m_OutputPath);
            if (name.EndsWith(extension, StringComparison.OrdinalIgnoreCase))
            {
                name = name.Substring(0, name.Length - extension.Length);
            }
            if (string.IsNullOrWhiteSpace(name) || name == "." || name == ".." ||
                name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 || name.EndsWith('.'))
            {
                m_Status.Text = "Enter a valid material instance name.";
                return;
            }
            string outputPath = FileSystem.NormalizePath(Path.Combine(Path.GetDirectoryName(m_OutputPath), name + extension));
            if (File.Exists(outputPath) || Directory.Exists(outputPath))
            {
                m_Status.Text = "The target file already exists. Choose another name.";
                return;
            }
            if (!AssetsImporting.CreateMaterialInstance(outputPath, parentMaterialID))
            {
                m_Status.Text = "Cannot create this instance. Check the parent Material and output log.";
                return;
            }
            Editor editor = Editor.Instance;
            ContentItem parent = editor.AssetDatabase.Find(Path.GetDirectoryName(outputPath));
            if (parent != null)
            {
                editor.AssetDatabase.RefreshFolder(parent, false);
            }
            ContentItem item = editor.AssetDatabase.Find(outputPath);
            if (item != null)
            {
                editor.Windows.ContentWin.Select(item, true);
            }
            base.OnSubmit();
        }
    }
}
