#nullable disable annotations

using SE.GUI;

namespace SE.Editor.GUI
{
    public class ContextMenuSeparator : ContextMenuItem
    {
        public string Group { get; }

        /// <summary>
        /// Initializes a new instance of the <see cref="ContextMenuSeparator"/> class.
        /// </summary>
        /// <param name="parent">The parent context menu.</param>
        public ContextMenuSeparator(ContextMenu parent)
            : this(parent, null)
        {
        }

        public ContextMenuSeparator(ContextMenu parent, string group)
            : base(parent, 8, 4)
        {
            if (!string.IsNullOrWhiteSpace(group))
            {
                Group = group;
                Height = 18;
            }
        }

        protected override float GetMinimumWidth()
        {
            if (Group == null)
            {
                return base.GetMinimumWidth();
            }
            return Style.Current.FontSmall.MeasureText(Group, TextLayoutOptions.Default).X + 32;
        }

        /// <inheritdoc />
        public override void Draw()
        {
            base.Draw();

            Style style = Style.Current;
            if (Group == null)
            {
                Render2D.FillRectangle(new Rectangle(0, 1, Width - 4, 1), style.LightBackground);
                return;
            }

            // Start in the icon gutter so the title is distinct from the commands below it.
            float left = 5 - X;
            float textWidth = style.FontSmall.MeasureText(Group, TextLayoutOptions.Default).X;
            Rectangle label = new Rectangle(left, 0, textWidth + 1, Height);
            Render2D.RenderText(style.FontSmall, Group, label, style.ForegroundGrey, TextAlignment.Near, TextAlignment.Center);
            float lineStart = left + textWidth + 6;
            if (lineStart < Width - 5)
            {
                Render2D.FillRectangle(new Rectangle(lineStart, Height * 0.5f, Width - lineStart - 5, 1), style.BorderNormal);
            }
        }
    }
}
