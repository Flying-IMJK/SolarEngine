using System;
using System.Collections.Generic;
using System.IO;

using SE.GUI;

namespace SE.Editor
{
    internal sealed class ContentItemTooltip : Tooltip
    {
        private const float Padding = 10.0f;
        private const float IconSize = 16.0f;

        private readonly List<(string Label, string Value)> m_Rows = new(6);
        private readonly List<Rectangle> m_ValueBounds = new(6);
        private string m_Title;
        private string m_Category;
        private SpriteHandle m_Icon;
        private Rectangle m_TitleBounds;
        private Rectangle m_CategoryBounds;

        public void SetItem(ContentItem item)
        {
            m_Icon = item.DefaultThumbnail;
            if (!m_Icon.IsValid)
            {
                m_Icon = item.Thumbnail;
            }
            if (!m_Icon.IsValid)
            {
                m_Icon = EditorIcons.Document128;
            }

            using StringReader reader = new StringReader(item.TooltipText);
            m_Title = reader.ReadLine();
            m_Category = reader.ReadLine();
            m_Rows.Clear();
            while (reader.ReadLine() is string line)
            {
                int separator = line.IndexOf(": ", StringComparison.Ordinal);
                if (separator >= 0)
                {
                    m_Rows.Add((line.Substring(0, separator), line.Substring(separator + 2)));
                }
                else
                {
                    m_Rows.Add((string.Empty, line));
                }
            }
        }

        protected override void PerformLayoutBeforeChildren()
        {
            Style style = Style.Current;
            Font font = style.FontMedium;
            TextLayoutOptions layout = TextLayoutOptions.Default;
            float labelWidth = 0;
            float valueWidth = 0;
            foreach ((string label, string value) in m_Rows)
            {
                labelWidth = MathF.Max(labelWidth, font.MeasureText(label, layout).X);
                valueWidth = MathF.Max(valueWidth, font.MeasureText(value, layout).X);
            }

            float valueX = Padding + MathF.Ceiling(labelWidth) + 16;
            float width = MathF.Max(valueX + valueWidth + Padding, style.FontLarge.MeasureText(m_Title, layout).X + 2 * Padding);
            width = Math.Clamp(MathF.Ceiling(width), 320, MaxWidth);
            layout.TextWrapping = TextWrapping.WrapChars;
            layout.Bounds.Width = width - 2 * Padding;
            float titleHeight = MathF.Ceiling(style.FontLarge.MeasureText(m_Title, layout).Y);
            m_TitleBounds = new Rectangle(Padding, Padding, layout.Bounds.Width, titleHeight);
            float iconOffset = IconSize + 5;
            layout.Bounds.Width -= iconOffset;
            float categoryHeight = MathF.Max(IconSize, MathF.Ceiling(font.MeasureText(m_Category, layout).Y));
            m_CategoryBounds = new Rectangle(Padding + iconOffset, m_TitleBounds.Bottom + 4, layout.Bounds.Width, categoryHeight);

            float y = m_CategoryBounds.Bottom + 2 * Padding;
            layout.Bounds.Width = width - valueX - Padding;
            m_ValueBounds.Clear();
            foreach ((string label, string value) in m_Rows)
            {
                float height = MathF.Ceiling(font.MeasureText(value, layout).Y);
                m_ValueBounds.Add(new Rectangle(valueX, y, layout.Bounds.Width, height));
                y += height + 5;
            }
            Size = new Float2(width, y - 5 + Padding);
        }

        public override void Draw()
        {
            Style style = Style.Current;
            Render2D.FillRectangle(new Rectangle(Float2.Zero, Size), style.BorderNormal);
            Render2D.FillRectangle(new Rectangle(1, 1, Width - 2, Height - 2), style.Background);
            Render2D.RenderText(style.FontLarge, m_Title, m_TitleBounds, style.Foreground, TextAlignment.Near, TextAlignment.Near, TextWrapping.WrapChars);
            float iconY = m_CategoryBounds.Y + (m_CategoryBounds.Height - IconSize) * 0.5f;
            Render2D.DrawSprite(m_Icon, new Rectangle(Padding, iconY, IconSize, IconSize), Color.White);
            Render2D.RenderText(style.FontMedium, m_Category, m_CategoryBounds, style.ForegroundGrey, TextAlignment.Near, TextAlignment.Center, TextWrapping.WrapChars);
            Render2D.FillRectangle(new Rectangle(Padding, m_CategoryBounds.Bottom + Padding, Width - 2 * Padding, 1), style.BorderNormal);

            for (int i = 0; i < m_Rows.Count; i++)
            {
                Rectangle bounds = m_ValueBounds[i];
                Rectangle labelBounds = new Rectangle(Padding, bounds.Y, bounds.X - Padding, bounds.Height);
                Render2D.RenderText(style.FontMedium, m_Rows[i].Label, labelBounds, style.ForegroundGrey);
                Render2D.RenderText(style.FontMedium, m_Rows[i].Value, bounds, style.Foreground, TextAlignment.Near, TextAlignment.Near, TextWrapping.WrapChars);
            }
        }
    }
}
