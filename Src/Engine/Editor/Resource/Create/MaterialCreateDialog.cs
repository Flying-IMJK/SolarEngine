using System;
using System.IO;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>Imports a complete .material source file as a named Material asset.</summary>
    public sealed class MaterialCreateDialog : Dialog
    {
        private readonly string m_OutputPath;
        private readonly TextBox m_Source;
        private readonly TextBox m_Name;
        private readonly Label m_Status;
        private readonly Button m_Create;

        public MaterialCreateDialog(string outputPath) : base("Create Material")
        {
            m_OutputPath = outputPath;
            m_DialogSize = new Float2(480, 250);
            new Label(12, 8, 450, 24) { Text = "Select the .material source file", HorizontalAlignment = TextAlignment.Near, Parent = this };
            m_Source = new TextBox(false, 12, 40, 360) { Height = 24, WatermarkText = "Path to a .material file", Parent = this };
            new Button(380, 40, 82, 24) { Text = "Browse", Parent = this }.Clicked += () =>
            {
                if (FileSystem.ShowOpenFileDialog(Editor.Instance.MainWindow, null, "Material files (*.material)\0*.material\0", false,
                    "Select material source", out string[] files) && files != null && files.Length > 0)
                {
                    m_Source.Text = files[0];
                }
            };
            new Label(12, 116, 60, 24) { Text = "Name", HorizontalAlignment = TextAlignment.Near, Parent = this };
            m_Name = new TextBox(false, 80, 116, 382)
            {
                Height = 24,
                Text = Path.GetFileNameWithoutExtension(outputPath),
                WatermarkText = "Enter material name",
                Parent = this,
            };
            m_Create = new Button(310, 210, 75, 24) { Text = "Create", Parent = this, Enabled = false };
            m_Create.Clicked += OnSubmit;
            new Button(394, 210, 75, 24) { Text = "Cancel", Parent = this }.Clicked += OnCancel;
            m_Status = new Label(12, 150, 450, 50) { HorizontalAlignment = TextAlignment.Near, Wrapping = TextWrapping.WrapWords, Parent = this };
            m_Source.TextChanged += () => m_Create.Enabled = !string.IsNullOrWhiteSpace(m_Source.Text);
        }

        public override void OnSubmit()
        {
            string sourcePath = m_Source.Text.Trim();
            if (!File.Exists(sourcePath) || !string.Equals(Path.GetExtension(sourcePath), ".material", StringComparison.OrdinalIgnoreCase))
            {
                m_Status.Text = "Select an existing .material source file.";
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
                m_Status.Text = "Enter a valid material name.";
                return;
            }
            string outputPath = FileSystem.NormalizePath(Path.Combine(Path.GetDirectoryName(m_OutputPath), name + extension));
            if (File.Exists(outputPath) || Directory.Exists(outputPath))
            {
                m_Status.Text = "The target file already exists. Choose another material name.";
                return;
            }
            if (!AssetsImporting.Import(sourcePath, outputPath, IntPtr.Zero))
            {
                m_Status.Text = "Cannot import this material. See the output log.";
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
