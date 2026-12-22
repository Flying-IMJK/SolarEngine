using System;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>
    /// Base class for managed editor tool windows. It mirrors Flax EditorWindow:
    /// the window owns a focused editor feature and registers itself with the
    /// managed WindowsModule for lifecycle and docking management.
    /// </summary>
    public abstract class EditorWindow : GUI.DockWindow
    {
        protected EditorWindow(Editor editor, bool hideOnClose, ScrollBars scrollBars = ScrollBars.None)
            : base(editor.UI.MasterDockPanel, hideOnClose, scrollBars)
        {
            Editor = editor;
            AutoFocus = true;

            Editor.Windows.RegisterWindow(this);
        }

        /// <summary>
        /// Gets the managed editor root that owns this window.
        /// </summary>
        protected Editor Editor { get; }
        public virtual Undo Undo => null;

        // Commit pending input before moving the history or changing selection.
        internal virtual Undo PrepareUndo() => Undo;

        public override void OnStartContainsFocus()
        {
            base.OnStartContainsFocus();
            // A floating window retains its focused child while another window is active.
            WindowRootControl root = RootWindow();
            if (root?.Window is Window window)
            {
                window.GetFocus += OnWindowGotFocus;
                if (!root.IsFocused)
                {
                    return;
                }
            }
            OnWindowGotFocus();
        }

        public override void OnEndContainsFocus()
        {
            if (RootWindow()?.Window is Window window)
            {
                window.GetFocus -= OnWindowGotFocus;
            }
            base.OnEndContainsFocus();
        }

        protected virtual void OnWindowGotFocus()
        {
            Editor.Windows.UndoTarget = this;
        }

        /// <summary>
        /// Determines whether this window is editing a given content item.
        /// </summary>
        public virtual bool IsEditingItem(ContentItem item)
        {
            return false;
        }

        /// <summary>
        /// Called before Editor will enter play mode.
        /// </summary>
        public virtual void OnPlayBeginning()
        {
        }

        /// <summary>
        /// Called when Editor is entering play mode.
        /// </summary>
        public virtual void OnPlayBegin()
        {
        }

        /// <summary>
        /// Called when Editor leaves the play mode.
        /// </summary>
        public virtual void OnPlayEnd()
        {
        }


        /// <summary>
        /// Called once after all default editor windows have been constructed.
        /// </summary>
        public virtual void OnInit()
        {
        }

        /// <summary>
        /// Called on every managed editor update.
        /// </summary>
        public virtual void OnUpdate()
        {
        }

        /// <summary>
        /// Called while the managed editor is shutting down.
        /// </summary>
        public virtual void OnExit()
        {
        }

        /// <summary>
        /// Called when Editor state gets changed.
        /// </summary>
        public virtual void OnEditorStateChanged()
        {
        }


        public override bool OnKeyDown(KeyboardKeys key)
        {
            if (base.OnKeyDown(key))
            {
                return true;
            }
            return HandleUndoShortcut(Root, key);
        }

        internal bool HandleUndoShortcut(RootControl root, KeyboardKeys key)
        {
            if ((key != KeyboardKeys.Z && key != KeyboardKeys.Y) || Undo == null || root == null || !root.GetKey(KeyboardKeys.Control))
            {
                return false;
            }
            for (Control child = root.GetFocusedControl(); child != null && child != this; child = child.Parent)
            {
                if (child is TextBoxBase)
                {
                    return true;
                }
            }
            if (key == KeyboardKeys.Y || root.GetKey(KeyboardKeys.Shift))
            {
                WindowsModule.Redo();
            }
            else
            {
                WindowsModule.Undo();
            }
            return true;
        }

        protected override void OnClose()
        {
            if (Editor.Windows.UndoTarget == this)
            {
                Editor.Windows.UndoTarget = null;
            }
            base.OnClose();
        }

        public override void OnDestroy()
        {
            if (IsDisposing)
            {
                return;
            }

            OnExit();

            Editor.Windows.UnregisterWindow(this);
            base.OnDestroy();
        }
    }
}
