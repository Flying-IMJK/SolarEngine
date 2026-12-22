using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    public sealed class UndoHistoryWindow : EditorWindow
    {
        private readonly VerticalPanel m_List;
        private readonly ToolStripButton m_Clear;
        private readonly Label m_Status;
        private EditorWindow m_Shown;
        private int m_Version = -1;

        public override Undo Undo => Editor.Windows.UndoTarget?.Undo;

        public UndoHistoryWindow(Editor editor) : base(editor, true)
        {
            Title = "Undo History";
            ToolStrip bar = new ToolStrip(24) { Parent = this };
            m_Clear = bar.AddButton("Clear", () =>
            {
                if (m_Shown != null && m_Shown == Editor.Windows.UndoTarget)
                {
                    m_Shown.PrepareUndo()?.Clear();
                }
            });
            m_Status = new Label
            {
                AnchorPreset = AnchorPresets.HorizontalStretchTop,
                Offsets = new Margin(0, 0, bar.Bottom, 24),
                Parent = this,
            };
            Panel scroll = new Panel(ScrollBars.Vertical)
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(0, 0, m_Status.Bottom, 0),
                Parent = this,
            };
            m_List = new VerticalPanel
            {
                AnchorPreset = AnchorPresets.HorizontalStretchTop,
                Offsets = Margin.Zero,
                AutoSize = true,
                IsScrollable = true,
                Parent = scroll,
            };
        }

        public override bool OnMouseDown(Float2 location, MouseButton button)
        {
            if (button == MouseButton.Left && !ContainsFocus)
            {
                // The host may have reactivated its previous document before dispatching this click.
                if (m_Shown != Editor.Windows.UndoTarget)
                {
                    if (m_Shown == null || m_Shown.IsDisposed || !m_Shown.Visible)
                    {
                        OnUpdate();
                        return true;
                    }
                    Editor.Windows.UndoTarget = m_Shown;
                }
                Focus(this);
            }
            return base.OnMouseDown(location, button);
        }

        protected override void OnWindowGotFocus()
        {
            // Keep the document as the undo target when activating the history window.
            Editor.Windows.UndoTarget?.PrepareUndo();
            OnUpdate();
        }

        public override void OnUpdate()
        {
            if (IsHidden)
            {
                return;
            }
            EditorWindow target = Editor.Windows.UndoTarget;
            Undo stack = target?.Undo;
            m_Clear.Enabled = stack != null && stack.Enabled && stack.Count > 0;
            string status = "No active document";
            if (stack != null)
            {
                string title = target.Title;
                if (stack == Editor.Undo)
                {
                    title = "Scenes";
                }
                status = $"{title}   {stack.Position} / {stack.Count}";
            }
            m_Status.Text = status;
            m_Status.TooltipText = status;
            if (target == m_Shown && (stack == null || stack.Version == m_Version))
            {
                return;
            }
            if (target != m_Shown)
            {
                // Cancel a Clear press that began on another document.
                m_Clear.Defocus();
                m_Shown = target;
            }
            m_List.DisposeChildren();
            if (stack == null)
            {
                return;
            }
            m_Version = stack.Version;
            m_List.IsLayoutLocked = true;
            for (int i = 0; i <= stack.Count; i++)
            {
                int position = i;
                string text = "Start of history";
                if (i > 0)
                {
                    text = stack.GetName(i - 1);
                }
                if (i == stack.Position)
                {
                    text = ">  " + text;
                }
                else if (i > stack.Position)
                {
                    text = "Redo   " + text;
                }
                Button row = new Button
                {
                    Height = 24,
                    AutoFocus = false,
                    Text = text,
                    TooltipText = text,
                    Enabled = stack.Enabled && i != stack.Position,
                    Parent = m_List,
                };
                row.Clicked += () =>
                {
                    // Finishing an edit may have replaced the branch these rows describe.
                    if (target == Editor.Windows.UndoTarget && stack == target.PrepareUndo() && stack.Version == m_Version)
                    {
                        stack.JumpTo(position);
                    }
                };
            }
            m_List.IsLayoutLocked = false;
            m_List.PerformLayout();
        }
    }
}
