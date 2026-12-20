#nullable disable annotations

using SE.GUI;

namespace SE.Editor.GUI
{
    /// <summary>
    /// Texture channel flags.
    /// </summary>
    public enum ChannelFlags
    {
        /// <summary>
        /// The none.
        /// </summary>
        None = 0,

        /// <summary>
        /// The red channel.
        /// </summary>
        Red = 1,

        /// <summary>
        /// The green channel.
        /// </summary>
        Green = 2,

        /// <summary>
        /// The blue channel.
        /// </summary>
        Blue = 4,

        /// <summary>
        /// The alpha channel.
        /// </summary>
        Alpha = 8,

        /// <summary>
        /// All texture channels.
        /// </summary>
        All = Red | Green | Blue | Alpha,
    }

    /// <summary>
    /// Base class for texture previews. Draws a surface in the UI and supports view moving/zooming.
    /// </summary>
    public abstract class TexturePreviewBase : ContainerControl
    {
        private Rectangle m_TextureRect;
        private Float2 m_LastMousePos;
        public bool IsFit { get; private set; } = true;
        public float ViewScale => m_ViewScale;
        private Float2 m_ViewPos;
        private float m_ViewScale = 1.0f;
        private bool m_IsMouseDown;

        /// <summary>
        /// Moves the view to the center.
        /// </summary>
        public void CenterView()
        {
            IsFit = true;
            m_ViewScale = 1.0f;
            m_ViewPos = Float2.Zero;
        }

        /// <inheritdoc />
        public override void Draw()
        {
            Render2D.PushClip(new Rectangle(Float2.Zero, Size));

            // Calculate texture view rectangle
            UpdateTextureRect();
            Rectangle textureRect = GetTextureViewRect();

            // Call drawing
            DrawTexture(ref textureRect);

            // Add overlay during debugger breakpoint hang
            /*if (Editor.Instance.Simulation.IsDuringBreakpointHang)
            {
                Rectangle bounds = new Rectangle(Float2.Zero, Size);
                Render2D.FillRectangle(bounds, new Color(0.0f, 0.0f, 0.0f, 0.2f));
                Render2D.RenderText(Style.Current.FontLarge, "Debugger breakpoint hit...", bounds, Color.White, TextAlignment.Center, TextAlignment.Center);
            }*/

            Render2D.PopClip();

            base.Draw();
        }

        /// <inheritdoc />
        public override void OnMouseEnter(Float2 location)
        {
            // Store mouse position
            m_LastMousePos = location;

            base.OnMouseEnter(location);
        }

        /// <inheritdoc />
        public override void OnMouseMove(Float2 location)
        {
            if (m_IsMouseDown)
            {
                m_ViewPos += location - m_LastMousePos;
                IsFit = false;
            }
            m_LastMousePos = location;
            base.OnMouseMove(location);
        }

        /// <inheritdoc />
        public override void OnMouseLeave()
        {
            if (!m_IsMouseDown)
            {
                Cursor = CursorType.Default;
            }
            base.OnMouseLeave();
        }

        /// <inheritdoc />
        public override bool OnMouseWheel(Float2 location, float delta)
        {
            if (base.OnMouseWheel(location, delta))
            {
                return true;
            }

            m_LastMousePos = location;
            ZoomAt(location, Mathf.Pow(1.2f, delta));
            return true;
        }

        /// <inheritdoc />
        public override bool OnMouseDown(Float2 location, MouseButton button)
        {
            if (base.OnMouseDown(location, button))
            {
                return true;
            }

            if (button != MouseButton.Left && button != MouseButton.Middle)
            {
                return false;
            }
            UpdateTextureRect();
            StartMouseCapture();
            m_IsMouseDown = true;
            m_LastMousePos = location;
            Cursor = CursorType.SizeAll;

            return true;
        }

        /// <inheritdoc />
        public override bool OnMouseUp(Float2 location, MouseButton button)
        {
            if (base.OnMouseUp(location, button))
            {
                return true;
            }

            if (!m_IsMouseDown || (button != MouseButton.Left && button != MouseButton.Middle))
            {
                return false;
            }
            EndMouseCapture();
            return true;
        }

        public override void OnEndMouseCapture()
        {
            m_IsMouseDown = false;
            Cursor = CursorType.Default;
            base.OnEndMouseCapture();
        }

        public void ZoomAt(Float2 location, float factor)
        {
            UpdateTextureRect();
            float scale = Mathf.Clamp(m_ViewScale * factor, 0.001f, 65536.0f);
            Float2 offset = location - Size * 0.5f;
            m_ViewPos = offset - (offset - m_ViewPos) * (scale / m_ViewScale);
            m_ViewScale = scale;
            IsFit = false;
        }

        /// <inheritdoc />
        protected TexturePreviewBase()
        {
            AnchorPreset = AnchorPresets.StretchAll;
            Offsets = Margin.Zero;
        }

        /// <summary>
        /// Updates the texture rectangle.
        /// </summary>
        protected void UpdateTextureRect()
        {
            CalculateTextureRect(ref m_TextureRect);
        }

        /// <summary>
        /// Calculates the texture rectangle.
        /// </summary>
        /// <param name="rect">The rectangle.</param>
        protected abstract void CalculateTextureRect(ref Rectangle rect);

        /// <summary>
        /// Calculates the texture rect fr the given texture and the view size.
        /// </summary>
        /// <param name="textureSize">Size of the texture.</param>
        /// <param name="viewSize">Size of the view.</param>
        /// <param name="result">The result.</param>
        protected static void CalculateTextureRect(Float2 textureSize, Float2 viewSize, ref Rectangle result)
        {
            Float2 size = Float2.Max(textureSize, Float2.One);
            size *= Mathf.Min(viewSize.X / size.X, viewSize.Y / size.Y);
            result = new Rectangle((viewSize - size) * 0.5f, size);
        }

        /// <summary>
        /// Draws the texture.
        /// </summary>
        /// <param name="rect">The target texture view rectangle.</param>
        protected abstract void DrawTexture(ref Rectangle rect);

        /// <summary>
        /// Gets the texture view rect (scaled and offseted).
        /// </summary>
        protected Rectangle GetTextureViewRect()
        {
            Float2 size = m_TextureRect.Size * m_ViewScale;
            return new Rectangle((Size - size) * 0.5f + m_ViewPos, size);
        }

        /// <inheritdoc />
        protected override void OnSizeChanged()
        {
            base.OnSizeChanged();

            float previousWidth = m_TextureRect.Width;
            UpdateTextureRect();
            if (!IsFit && previousWidth > 0 && m_TextureRect.Width > 0)
            {
                // Preserve the texel scale when resizing the dock or inspector.
                m_ViewScale *= previousWidth / m_TextureRect.Width;
            }
        }
    }

    /// <summary>Interactive asset preview. Thumbnails continue to use the simple preview controls.</summary>
    internal sealed class TexturePreview : TexturePreviewBase
    {
        internal enum Backdrop
        {
            Checker,
            Gray,
            Black,
            White,
        }

        public TextureBase Asset;
        public int MipLevel = -1;
        public ChannelFlags Channels = ChannelFlags.Red | ChannelFlags.Green | ChannelFlags.Blue;
        public Backdrop Background;

        public Int2 DisplaySize => new Int2(Mathf.Max(1, Asset.Width() >> Mathf.Max(0, MipLevel)), Mathf.Max(1, Asset.Height() >> Mathf.Max(0, MipLevel)));

        public float PixelScale
        {
            get
            {
                Int2 size = DisplaySize;
                return Mathf.Min(Width / size.X, Height / size.Y) * ViewScale;
            }
        }

        public void ActualSize()
        {
            if (Asset != null && Width > 0 && Height > 0)
            {
                CenterView();
                ZoomAt(Size * 0.5f, 1.0f / PixelScale);
            }
        }

        protected override void CalculateTextureRect(ref Rectangle rect)
        {
            if (Asset == null || !Asset.IsLoaded())
            {
                rect = new Rectangle();
                return;
            }
            Int2 size = DisplaySize;
            CalculateTextureRect(new Float2(size.X, size.Y), Size, ref rect);
        }

        protected override void DrawTexture(ref Rectangle rect)
        {
            if (Asset == null || !Asset.IsLoaded() || rect.Width <= 0 || rect.Height <= 0)
            {
                return;
            }
            int resident = Asset.GetResidentMipLevels();
            if (resident == 0 || (MipLevel >= 0 && MipLevel < Asset.GetMipLevels() - resident))
            {
                return;
            }

            Color color = Background == Backdrop.Black ? Color.Black : Background == Backdrop.White ? Color.White : Color.Gray;
            Render2D.FillRectangle(rect, color);
            if (Background == Backdrop.Checker && (Channels & ChannelFlags.Alpha) != 0 && Channels != ChannelFlags.Alpha)
            {
                // Limit the checker pattern to visible cells even at extreme zoom.
                const int Cell = 12;
                float x0 = Mathf.Max(0, rect.Left);
                float y0 = Mathf.Max(0, rect.Top);
                float x1 = Mathf.Min(Width, rect.Right);
                float y1 = Mathf.Min(Height, rect.Bottom);
                for (int row = 0; y0 + row * Cell < y1; row++)
                {
                    float y = y0 + row * Cell;
                    for (float x = x0 + (row & 1) * Cell; x < x1; x += Cell * 2)
                    {
                        Render2D.FillRectangle(new Rectangle(x, y, Mathf.Min(Cell, x1 - x), Mathf.Min(Cell, y1 - y)), Color.FromRGB(0x565656));
                    }
                }
            }
            Render2D.DrawTexturePreview(Asset, rect, MipLevel, (int)Channels, PixelScale > 1.0f);
        }

        public bool GetPixelPosition(int mip, out Int2 pixel, out int face)
        {
            pixel = default;
            face = 0;
            if (!IsMouseOver || Asset == null || Root == null)
            {
                return false;
            }
            UpdateTextureRect();
            Rectangle rect = GetTextureViewRect();
            Float2 position = PointFromWindow(Root.GetMousePosition());
            if (rect.Width <= 0 || rect.Height <= 0 || !rect.Contains(position) || !new Rectangle(Float2.Zero, Size).Contains(position))
            {
                return false;
            }

            Float2 uv = (position - rect.Location) / rect.Size;
            if (Asset is CubeTexture)
            {
                // Match CubePreviewDirection, then invert CubeFaceDirection for the dominant axis.
                float x = uv.X * 2 - 1;
                float y = 1 - uv.Y * 2;
                float r2 = x * x + y * y;
                if (r2 > 1)
                {
                    return false;
                }
                float z = Mathf.Sqrt(1 - r2);
                x *= 2 * z;
                y *= 2 * z;
                z = 1 - 2 * r2;
                float ax = Mathf.Abs(x);
                float ay = Mathf.Abs(y);
                float az = Mathf.Abs(z);
                if (ax >= ay && ax >= az)
                {
                    face = x >= 0 ? 0 : 1;
                    uv = new Float2(x >= 0 ? -z : z, -y) / ax;
                }
                else if (ay >= az)
                {
                    face = y >= 0 ? 2 : 3;
                    uv = new Float2(x, y >= 0 ? z : -z) / ay;
                }
                else
                {
                    face = z >= 0 ? 4 : 5;
                    uv = new Float2(z >= 0 ? x : -x, -y) / az;
                }
                uv = (uv + Float2.One) * 0.5f;
            }

            int width = Mathf.Max(1, Asset.Width() >> mip);
            int height = Mathf.Max(1, Asset.Height() >> mip);
            pixel = new Int2(Mathf.Clamp((int)(uv.X * width), 0, width - 1), Mathf.Clamp((int)(uv.Y * height), 0, height - 1));
            return true;
        }
    }

    /// <summary>
    /// Texture preview GUI control. Draws <see cref="Texture"/> in the UI and supports view moving/zomming.
    /// </summary>
    /// <seealso cref="TexturePreviewBase" />
    public class SimpleTexturePreview : TexturePreviewBase
    {
        private Texture m_Asset;

        /// <summary>
        /// Gets or sets the asset to preview.
        /// </summary>
        public Texture Asset
        {
            get
            {
                return m_Asset;
            }
            set
            {
                if (m_Asset != value)
                {
                    m_Asset = value;
                    UpdateTextureRect();
                }
            }
        }

        /// <summary>
        /// Gets or sets the color used to multiply texture colors.
        /// </summary>
        public Color Color = SE.Color.White;

        /// <inheritdoc />
        protected override void CalculateTextureRect(ref Rectangle rect)
        {
            CalculateTextureRect(m_Asset != null ? m_Asset.Size() : new Float2(100), Size, ref rect);
        }

        /// <inheritdoc />
        protected override void DrawTexture(ref Rectangle rect)
        {
            // Background
            Render2D.FillRectangle(rect, SE.Color.Gray);

            // Check if has loaded asset
            if (m_Asset != null && m_Asset.IsLoaded())
            {
                Render2D.DrawTexture(m_Asset, rect, Color);
            }
        }
    }

    /// <summary>
    /// Sprite atlas preview GUI control. Draws <see cref="SpriteAtlas"/> in the UI and supports view moving/zomming.
    /// </summary>
    /// <seealso cref="TexturePreviewBase" />
    public class SimpleSpriteAtlasPreview : TexturePreviewBase
    {
        private SpriteAtlas m_Asset;

        /// <summary>
        /// Gets or sets the asset to preview.
        /// </summary>
        public SpriteAtlas Asset
        {
            get
            {
                return m_Asset;
            }
            set
            {
                if (m_Asset != value)
                {
                    m_Asset = value;
                    UpdateTextureRect();
                }
            }
        }

        /// <summary>
        /// Gets or sets the color used to multiply texture colors.
        /// </summary>
        public Color Color = SE.Color.White;

        /// <inheritdoc />
        protected override void CalculateTextureRect(ref Rectangle rect)
        {
            CalculateTextureRect(m_Asset != null ? m_Asset.Size() : new Float2(100), Size, ref rect);
        }

        /// <inheritdoc />
        protected override void DrawTexture(ref Rectangle rect)
        {
            // Background
            Render2D.FillRectangle(rect, SE.Color.Gray);

            // Check if has loaded asset
            if (m_Asset != null && m_Asset.IsLoaded())
            {
                Render2D.DrawTexture(m_Asset, rect, Color);
            }
        }
    }
}
