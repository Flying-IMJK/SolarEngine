using System;
using System.Collections.Generic;
using System.Threading.Tasks;

using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>Displays texture assets and applies import settings only on explicit reimport.</summary>
    public sealed class TextureWindow : AssetEditorWindowBase<TextureBase>
    {
        private sealed class ImportEditor : GenericEditor
        {
            protected override List<ItemInfo> GetItemsForType(Type type)
            {
                List<ItemInfo> items = GetItemsForType(type, true, true);
                items.RemoveAll(item => item.Name == nameof(TextureUtilsOptions.IsAtlas));
                return items;
            }
        }

        private sealed class PropertiesEditor : CustomEditor
        {
            public TextureWindow Window;

            public override void Initialize(LayoutElementsContainer layout)
            {
                TextureBase asset = Window.m_Asset;
                GroupElement info = layout.Group("Texture Info");
                info.AddPropertyItem("Type").Label(asset is CubeTexture ? "Cube Texture" : "Texture 2D");
                info.AddPropertyItem("Dimensions").Label($"{asset.Width()} × {asset.Height()}" + (asset is CubeTexture ? " × 6" : string.Empty));
                info.AddPropertyItem("Format").Label(asset.Format().ToString());
                info.AddPropertyItem("Mip Levels").Label(asset.GetMipLevels().ToString());
                Window.m_Resident = info.AddPropertyItem("Resident").Label(string.Empty).Label;
                Window.m_Memory = info.AddPropertyItem("GPU Memory").Label(string.Empty).Label;

                GroupElement settings = layout.Group("Import Settings");
                if (Window.m_HasSettings)
                {
                    ValueContainer values = new ValueContainer(typeof(TextureImportSettings).GetField(nameof(TextureImportSettings.Settings)), Values);
                    settings.Object(values, new ImportEditor());
                }
                else
                {
                    settings.Label("Import settings unavailable");
                }

                GroupElement source = layout.Group("Source");
                string path = asset.GetImportPath();
                if (string.IsNullOrEmpty(path))
                {
                    source.Label("No source file");
                    return;
                }
                TextBox text = source.TextBox().TextBox;
                text.IsReadOnly = true;
                text.Text = path;
                text.TooltipText = path;
                if (System.IO.File.Exists(path))
                {
                    source.Button("Show in Explorer").Button.Clicked += () => FileSystem.ShowFileExplorer(System.IO.Path.GetDirectoryName(path));
                }
                else
                {
                    source.Label("Source file missing");
                }
            }
        }

        private sealed class MipComboBox : ComboBox
        {
            public int FirstResident;

            protected override void OnLayoutMenuButton(ContextMenuButton button, int index, bool construct = false)
            {
                base.OnLayoutMenuButton(button, index, construct);
                button.Enabled = index == 0 || index > FirstResident;
            }
        }

        private sealed class ChannelButton : ToolStripButton
        {
            private readonly TextureWindow m_Window;
            private readonly ChannelFlags m_Channel;

            public ChannelButton(TextureWindow window, ChannelFlags channel, string name) : base(window.ToolStrip.ItemsHeight, SpriteHandle.Invalid)
            {
                m_Window = window;
                m_Channel = channel;
                Text = " " + name + " ";
                TooltipText = channel + " (double-click to isolate)";
                Clicked = () => window.SetChannels(window.m_Preview.Channels ^ channel);
                Parent = window.ToolStrip;
            }

            public override bool OnMouseDoubleClick(Float2 location, MouseButton button)
            {
                if (button != MouseButton.Left)
                {
                    return base.OnMouseDoubleClick(location, button);
                }
                m_Window.SetChannels(m_Channel);
                return true;
            }
        }

        private static readonly string[] FaceNames = { "+X", "-X", "+Y", "-Y", "+Z", "-Z" };
        private readonly TexturePreview m_Preview;
        private readonly SplitPanel m_Split;
        private readonly CustomEditorPresenter m_Presenter;
        private readonly TextureImportSettings m_Settings = new TextureImportSettings();
        private readonly ToolStripButton m_Reimport;
        private readonly ChannelButton[] m_Channels = new ChannelButton[4];
        private readonly MipComboBox m_Mips;
        private readonly Label m_Status;
        private readonly Label m_Zoom;
        private readonly Panel m_Swatch;
        private Label m_Resident;
        private Label m_Memory;
        private bool m_HasSettings;
        private TextureUtilsOptions m_LoadedSettings;
        private bool m_Pending;
        private bool m_ResetMip;
        private float m_SplitPosition = 0.72f;
        private int m_ResidentCount = -1;
        private Task<Color> m_Read;
        private (int Mip, int Face, Int2 Pixel) m_Request;
        private string m_PixelText = string.Empty;

        internal static void Open(AssetItem item)
        {
            Editor editor = Editor.Instance;
            foreach (EditorWindow window in editor.Windows.Windows)
            {
                if (window.IsEditingItem(item))
                {
                    window.FocusOrShow();
                    return;
                }
            }
            new TextureWindow(editor, item).Show(DockState.DockFill, editor.Windows.EditScene);
        }

        public TextureWindow(Editor editor, AssetItem item) : base(editor, item)
        {
            m_Split = new SplitPanel(Orientation.Horizontal, ScrollBars.None, ScrollBars.Vertical)
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(0, 0, m_Toolstrip.Bottom, 24),
                SplitterValue = m_SplitPosition,
                Parent = this,
            };
            m_Preview = new TexturePreview { Parent = m_Split.Panel1 };
            m_Presenter = new CustomEditorPresenter("Loading texture...") { OverrideEditor = new PropertiesEditor { Window = this } };
            m_Presenter.Panel.Parent = m_Split.Panel2;
            m_Presenter.Undo = Undo;

            m_Reimport = m_Toolstrip.AddButton("Reimport", Reimport);
            m_Reimport.Enabled = false;
            m_Toolstrip.AddSeparator();
            for (int i = 0; i < m_Channels.Length; i++)
            {
                m_Channels[i] = new ChannelButton(this, (ChannelFlags)(1 << i), "RGBA"[i].ToString());
            }
            SetChannels(m_Preview.Channels);
            m_Toolstrip.AddSeparator();
            m_Mips = new MipComboBox { Width = 113, Parent = m_Toolstrip };
            m_Mips.AddItem("Mip Auto");
            m_Mips.SelectedIndex = 0;
            m_Mips.SelectedIndexChanged += OnMipChanged;
            m_Toolstrip.AddButton("Fit", m_Preview.CenterView);
            m_Toolstrip.AddButton("1:1", m_Preview.ActualSize);
            m_Toolstrip.AddSeparator();
            ComboBox background = new ComboBox { Width = 94, TooltipText = "Background", Parent = m_Toolstrip };
            background.AddItems(new List<string>(Enum.GetNames<TexturePreview.Backdrop>()));
            background.SelectedIndex = 0;
            background.SelectedIndexChanged += box => m_Preview.Background = (TexturePreview.Backdrop)box.SelectedIndex;
            m_Toolstrip.AddButton("Inspector", ToggleInspector).SetChecked(true).SetAutoCheck(true);

            Panel bar = new Panel(ScrollBars.None)
            {
                AnchorPreset = AnchorPresets.HorizontalStretchBottom,
                Offsets = new Margin(0, 0, -24, 24),
                BackgroundColor = Style.Current.LightBackground,
                Parent = this,
            };
            m_Status = new Label
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(6, 156, 0, 0),
                HorizontalAlignment = TextAlignment.Near,
                Text = "Loading texture...",
                Parent = bar,
            };
            m_Swatch = new Panel(ScrollBars.None) { AnchorPreset = AnchorPresets.TopRight, Offsets = new Margin(-148, 16, 4, 16), Visible = false, Parent = bar };
            Button minus = new Button { Text = "-", AnchorPreset = AnchorPresets.TopRight, Offsets = new Margin(-124, 24, 1, 22), Parent = bar };
            minus.Clicked += () => m_Preview.ZoomAt(m_Preview.Size * 0.5f, 1.0f / 1.2f);
            m_Zoom = new Label { AnchorPreset = AnchorPresets.TopRight, Offsets = new Margin(-100, 74, 0, 24), Parent = bar };
            Button plus = new Button { Text = "+", AnchorPreset = AnchorPresets.TopRight, Offsets = new Margin(-26, 24, 1, 22), Parent = bar };
            plus.Clicked += () => m_Preview.ZoomAt(m_Preview.Size * 0.5f, 1.2f);
        }

        private void ToggleInspector()
        {
            if (m_Split.Panel2.Visible)
            {
                m_SplitPosition = m_Split.SplitterValue;
                m_Split.Panel2.Visible = false;
                m_Split.SplitterValue = 1;
            }
            else
            {
                m_Split.Panel2.Visible = true;
                m_Split.SplitterValue = m_SplitPosition;
            }
        }

        private void SetChannels(ChannelFlags channels)
        {
            if (channels == ChannelFlags.None)
            {
                channels = ChannelFlags.Red | ChannelFlags.Green | ChannelFlags.Blue;
            }
            m_Preview.Channels = channels;
            for (int i = 0; i < m_Channels.Length; i++)
            {
                m_Channels[i].Checked = ((int)channels & (1 << i)) != 0;
            }
        }

        private void OnMipChanged(ComboBox box)
        {
            int level = box.SelectedIndex - 1;
            if (level < -1 || m_Preview.MipLevel == level)
            {
                return;
            }
            bool actualSize = m_Preview.Asset != null && !m_Preview.IsFit && Mathf.Abs(m_Preview.PixelScale - 1) < 0.0001f;
            m_Preview.MipLevel = level;
            m_ResetMip = false;
            if (actualSize)
            {
                m_Preview.ActualSize();
            }
        }

        protected override void OnHistoryChanged(IUndoAction action)
        {
            m_Pending = m_HasSettings && !m_Settings.Settings.Equals(m_LoadedSettings);
        }

        protected override void OnAssetLoaded()
        {
            StopReading();
            m_Preview.Asset = m_Asset;
            m_ResidentCount = -1;
            if (m_Preview.MipLevel >= m_Asset.GetMipLevels())
            {
                m_Preview.MipLevel = -1;
                m_ResetMip = true;
            }
            m_Presenter.Deselect();
            if (!m_LastImportFailed)
            {
                m_Settings.Settings = TextureUtilsOptions.Default;
                m_HasSettings = AssetsImporting.TryRestoreImportOptions(ref m_Settings.Settings, Item.Path);
                m_LoadedSettings = m_Settings.Settings;
                m_Pending = false;
            }
            m_Presenter.Select(m_Settings);
            m_Presenter.ReadOnly = false;
            base.OnAssetLoaded();
        }

        protected override void OnAssetReloading()
        {
            StopReading();
            m_Preview.Asset = null;
            m_Presenter.Deselect();
            m_Reimport.Enabled = false;
            base.OnAssetReloading();
        }

        protected override void OnAssetLoadFailed()
        {
            StopReading();
            m_Preview.Asset = null;
            m_Presenter.Deselect();
            m_Presenter.NoSelectionText = "Texture load failed";
            m_Presenter.BuildLayout();
            base.OnAssetLoadFailed();
        }

        internal override Undo PrepareUndo()
        {
            if (m_IsImporting || m_IsWaitingForLoaded)
            {
                return null;
            }
            m_Presenter.FinishEditing();
            return Undo;
        }

        private void Reimport()
        {
            if (!m_HasSettings || m_IsImporting || m_Item is not BinaryAssetItem binary)
            {
                return;
            }
            m_Presenter.Update();
            m_Presenter.FinishEditing();
            if (m_Settings.Settings.Type == TextureFormatType.Unknown || (m_Settings.Settings.Type == TextureFormatType.CubeMap) != (m_Asset is CubeTexture) || m_Settings.Settings.IsAtlas)
            {
                MessageBox.Show("Choose a format that preserves the current texture asset type.", "Reimport Texture");
                return;
            }
            if (binary.GetImportPath(out string path) || !System.IO.File.Exists(path))
            {
                MessageBox.Show("Restore the source file before reimporting.", "Reimport Texture");
                return;
            }

            StopReading();
            m_IsImporting = true;
            m_LastImportFailed = false;
            m_Presenter.ReadOnly = true;
            m_Reimport.Enabled = false;
            Editor.Importing.Reimport(binary, new TextureImportSettings { Settings = m_Settings.Settings }, true);
        }

        public override void OnUpdate()
        {
            base.OnUpdate();
            if (m_IsImporting || m_IsWaitingForLoaded || m_Preview.Asset == null || !m_Preview.Asset.IsLoaded())
            {
                m_Status.Text = m_IsImporting ? "Reimporting texture..." : m_Asset != null && m_Asset.LastLoadFailed() ? "Texture load failed" : "Loading texture...";
                m_Swatch.Visible = false;
                m_Zoom.Text = string.Empty;
                m_Reimport.Enabled = false;
                return;
            }

            int total = m_Asset.GetMipLevels();
            int resident = m_Asset.GetResidentMipLevels();
            int first = total - resident;
            if (m_ResidentCount != resident)
            {
                m_ResidentCount = resident;
                m_Mips.FirstResident = first;
                m_Mips.Items.Clear();
                m_Mips.AddItem("Mip Auto");
                for (int i = 0; i < total; i++)
                {
                    m_Mips.AddItem(i < first ? $"Mip {i} (N/A)" : $"Mip {i}");
                }
                m_Mips.SelectedIndex = m_Preview.MipLevel + 1;
            }
            m_Reimport.Enabled = m_HasSettings;
            m_Resident.Text = $"{resident} / {total}";
            m_Memory.Text = NumberFormatter.FormatBytes(m_Asset.GetCurrentMemoryUsage());
            float scale = m_Preview.PixelScale;
            m_Zoom.Text = $"{scale * 100:0.##}%";
            int mip = m_Preview.MipLevel;
            bool available = resident > 0 && (mip == -1 || mip >= first);
            string message = string.Empty;
            if (m_LastImportFailed)
            {
                message = "Import failed. ";
            }
            if (m_Pending)
            {
                message += "Pending reimport. ";
            }
            else if (m_ResetMip)
            {
                message += "Previous mip unavailable. ";
            }
            if (!available || scale <= 0)
            {
                m_Status.Text = message + (resident == 0 ? "Waiting for resident mips..." : $"Mip {mip} unavailable");
                m_Swatch.Visible = false;
                return;
            }

            // The automatic sampler can blend levels. Label the CPU probe's nearest reference mip explicitly.
            int reference = mip < 0 ? Mathf.Clamp(Mathf.RoundToInt(-MathF.Log2(scale)), first, total - 1) : mip;
            UpdatePixel(reference);
            Int2 size = m_Preview.DisplaySize;
            string level = mip < 0 ? $"Auto (probe {reference})" : $"Mip {mip}";
            m_Status.Text = $"{message}{size.X} × {size.Y}    {m_Asset.Format()}    {level}    {m_PixelText}";
            m_Status.TooltipText = m_Status.Text;
        }

        private void UpdatePixel(int mip)
        {
            if (!m_Preview.GetPixelPosition(mip, out Int2 pixel, out int face))
            {
                m_Swatch.Visible = false;
                m_PixelText = string.Empty;
                return;
            }

            bool current = m_Request.Mip == mip && m_Request.Face == face && m_Request.Pixel == pixel;
            if (current && m_Swatch.Visible)
            {
                return;
            }
            string prefix = m_Asset is CubeTexture ? FaceNames[face] + "  " : string.Empty;
            string position = $"{prefix}X {pixel.X}  Y {pixel.Y}";
            m_Swatch.Visible = false;
            m_PixelText = position;

            // Keep one request in flight. Ignore a completed result if the cursor has moved.
            if (m_Read != null)
            {
                if (!m_Read.IsCompleted)
                {
                    return;
                }
                Color color = m_Read.GetAwaiter().GetResult();
                m_Read = null;
                if (current)
                {
                    PixelFormat format = m_Asset.Format();
                    bool floatingPoint = format is PixelFormat.R32G32B32A32_Float or PixelFormat.R32G32B32_Float or PixelFormat.R16G16B16A16_Float
                        or PixelFormat.R32G32_Float or PixelFormat.R16G16_Float or PixelFormat.R32_Float or PixelFormat.R16_Float or PixelFormat.R11G11B10_Float
                        or PixelFormat.BC6H_SF16 or PixelFormat.BC6H_UF16 or PixelFormat.BC4_SNorm or PixelFormat.BC5_SNorm;
                    m_Swatch.BackgroundColor = new Color(color.R, color.G, color.B, 1);
                    m_Swatch.Visible = true;
                    if (format is PixelFormat.R8G8B8A8_UNorm_SRGB or PixelFormat.B8G8R8A8_UNorm_SRGB or PixelFormat.BC1_UNorm_SRGB
                        or PixelFormat.BC2_UNorm_SRGB or PixelFormat.BC3_UNorm_SRGB or PixelFormat.BC7_UNorm_SRGB)
                    {
                        color = color.ToSRgb();
                    }
                    m_PixelText = position + (floatingPoint
                        ? $"    RGBA  {color.R:0.####}  {color.G:0.####}  {color.B:0.####}  {color.A:0.####}"
                        : $"    RGBA  {Mathf.RoundToInt(color.R * 255)}  {Mathf.RoundToInt(color.G * 255)}  {Mathf.RoundToInt(color.B * 255)}  {Mathf.RoundToInt(color.A * 255)}");
                    return;
                }
            }

            TextureBase asset = m_Asset;
            m_Request = (mip, face, pixel);
            m_Read = Task.Run(() =>
            {
                try
                {
                    return asset.ReadPixel(pixel.X, pixel.Y, mip, face);
                }
                catch (Exception ex)
                {
                    Debug.Log(ex);
                    return Color.Black;
                }
            });
        }

        private void StopReading()
        {
            // Finish the native read before the asset can be unloaded or replaced.
            m_Read?.GetAwaiter().GetResult();
            m_Read = null;
            m_Swatch.Visible = false;
            m_PixelText = string.Empty;
        }

        protected override void UnlinkItem()
        {
            StopReading();
            m_Preview.Asset = null;
            m_Presenter.Deselect();
            base.UnlinkItem();
        }
    }
}
