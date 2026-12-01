using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>
    /// Shows Shader source metadata and loading state without owning its source file.
    /// </summary>
    public sealed class ShaderWindow : AssetEditorWindowBase<Shader>
    {
        private readonly Label m_Status;
        private readonly Label m_Source;
        private readonly ToolStripButton m_Reimport;

        public ShaderWindow(Editor editor, AssetItem item) : base(editor, item)
        {
            m_Reimport = m_Toolstrip.AddButton("Reimport", () =>
            {
                if (m_Item is BinaryAssetItem binary)
                {
                    Editor.Importing.Reimport(binary, skipSettingsDialog: false);
                }
            });
            Panel panel = new Panel(ScrollBars.Vertical)
            {
                Parent = this,
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(4, 4, 30, 4),
            };
            new Label(8, 4, 520, 24) { Text = item.Path, HorizontalAlignment = TextAlignment.Near, Parent = panel };
            new Label(8, 32, 520, 24) { Text = "ID: " + item.Id, HorizontalAlignment = TextAlignment.Near, Parent = panel };
            m_Status = new Label(8, 60, 520, 24) { HorizontalAlignment = TextAlignment.Near, Parent = panel };
            m_Source = new Label(8, 92, 520, 70)
            {
                HorizontalAlignment = TextAlignment.Near,
                Wrapping = TextWrapping.WrapWords,
                Parent = panel,
            };
        }

        public override void OnUpdate()
        {
            base.OnUpdate();
            m_Status.Text = m_IsImporting ? "Importing Shader..." : m_LastImportFailed ? "Shader import failed. Correct the source and reimport." :
                m_Asset == null ? "Loading Shader..." : m_Asset.LastLoadFailed() ? "Shader load failed. See the output log and reimport." :
                m_Asset.IsLoaded() ? "Shader loaded" : "Loading Shader...";
            string source = m_Asset?.GetImportPath();
            m_Source.Text = "Source: " + (string.IsNullOrEmpty(source) ? "Unavailable" : source);
            m_Source.TooltipText = source ?? string.Empty;
            m_Reimport.Enabled = !m_IsImporting && !string.IsNullOrEmpty(source);
        }
    }
}
