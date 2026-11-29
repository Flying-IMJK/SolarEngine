using System;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>Selects an explicit Shader before entering the existing native material creator.</summary>
    public sealed class MaterialCreateDialog : Dialog
    {
        private readonly string m_OutputPath;
        private readonly AssetPicker m_Shader;
        private readonly Label m_Status;
        private readonly Button m_Create;

        public MaterialCreateDialog(string outputPath) : base("Create Material")
        {
            m_OutputPath = outputPath;
            m_DialogSize = new Float2(480, 210);
            new Label(12, 8, 450, 24) { Text = "Select the Shader for this material", HorizontalAlignment = TextAlignment.Near, Parent = this };
            m_Shader = new AssetPicker(typeof(Shader), new Float2(12, 40)) { Width = 450, Parent = this };
            m_Create = new Button(310, 170, 75, 24) { Text = "Create", Parent = this, Enabled = false };
            m_Create.Clicked += OnSubmit;
            new Button(394, 170, 75, 24) { Text = "Cancel", Parent = this }.Clicked += OnCancel;
            m_Status = new Label(12, 110, 450, 50) { HorizontalAlignment = TextAlignment.Near, Wrapping = TextWrapping.WrapWords, Parent = this };
            m_Shader.SelectedItemChanged += () => m_Create.Enabled = m_Shader.Validator.SelectedID != Guid.Empty;
        }

        public override void OnSubmit()
        {
            Guid shaderId = m_Shader.Validator.SelectedID;
            if (shaderId == Guid.Empty)
            {
                return;
            }
            if (System.IO.File.Exists(m_OutputPath))
            {
                m_Status.Text = "The target file already exists. Choose another material name.";
                return;
            }
            MaterialOptions options = new MaterialOptions { ShaderID = shaderId };
            if (!AssetsImporting.Create(AssetsImporting.CreateMaterialTag, m_OutputPath, options))
            {
                m_Status.Text = "Cannot create this material. Check the Shader's load state and required Programs in the output log.";
                return;
            }
            Editor editor = Editor.Instance;
            ContentItem parent = editor.AssetDatabase.Find(System.IO.Path.GetDirectoryName(m_OutputPath));
            if (parent != null)
            {
                editor.AssetDatabase.RefreshFolder(parent, false);
            }
            ContentItem item = editor.AssetDatabase.Find(m_OutputPath);
            if (item != null)
            {
                editor.Windows.ContentWin.Select(item, true);
            }
            base.OnSubmit();
        }
    }
}
