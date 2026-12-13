using System;
using System.Globalization;
using SE.Editor.Gizmo;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    public partial class EditorGizmoViewport
    {
        private ViewportWidgetButton m_MoveButton;
        private ViewportWidgetButton m_RotateButton;
        private ViewportWidgetButton m_ScaleButton;
        private ViewportWidgetButton m_SpaceButton;
        private ViewportWidgetButton m_PivotButton;
        private ViewportWidgetButton m_RotationSnapButton;
        private ViewportWidgetButton m_ScaleSnapButton;
        private ViewportWidgetButton m_TranslationStepButton;
        private ViewportWidgetButton m_RotationStepButton;
        private ViewportWidgetButton m_ScaleStepButton;

        private void BuildToolStrip(ToolStrip toolStrip)
        {
            ArgumentNullException.ThrowIfNull(toolStrip);
            // The scene view groups projection with its other view settings. Previews keep the standalone button.
            _orthographicModeButton.Visible = false;
            ContextMenu viewMenu = new ContextMenu { MinimumWidth = 200 };
            ContextMenuButton projection = viewMenu.AddButton("Perspective", button =>
            {
                OnOrthographicModeToggled(button);
                Focus();
            });
            ContextMenuButton focusSelection = viewMenu.AddButton("Focus Selection", () =>
            {
                FocusSelection();
                Focus();
            });
            focusSelection.Icon = EditorIcons.CenterView64;
            viewMenu.AddSeparator();

            ContextMenuButton actorGizmos = viewMenu.AddButton("Gizmos", button =>
            {
                RenderView view = m_Task.View;
                view.DrawGizmos = button.Checked;
                m_Task.View = view;
                Focus();
            }).SetAutoCheck(true);
            actorGizmos.Icon = EditorIcons.Gizmos32;
            actorGizmos.CheckOnRight = true;

            ContextMenuButton translationSnap = viewMenu.AddButton("Translation Snapping", button =>
            {
                TransformGizmo.TranslationSnapEnable = button.Checked;
                Focus();
            }).SetAutoCheck(true);
            translationSnap.Icon = EditorIcons.Grid32;
            translationSnap.CheckOnRight = true;
            translationSnap.TooltipText = "Ctrl temporarily enables snapping.";

            viewMenu.VisibleChanged += control =>
            {
                if (!viewMenu.Visible)
                {
                    return;
                }
                projection.Text = UseOrthographicProjection ? "Orthographic" : "Perspective";
                projection.Icon = UseOrthographicProjection ? EditorIcons.Orthographic32 : EditorIcons.Perspective32;
                projection.TooltipText = UseOrthographicProjection ? "Switch to perspective" : "Switch to orthographic";
                focusSelection.Enabled = TransformGizmo.SelectedParents.Count > 0 && !TransformGizmo.IsTransforming;
                actorGizmos.Checked = m_Task.View.DrawGizmos;
                translationSnap.Checked = TransformGizmo.TranslationSnapEnable;
            };
            m_ToolStripMenus.Add(viewMenu);
            m_ToolStripItems.Add(new ViewportWidgetButton(string.Empty, EditorIcons.ViewSetting32, viewMenu)
            {
                Parent = toolStrip, Tag = this, TooltipText = "View Setting",
            });
            m_ToolStripItems.Add(toolStrip.AddSeparator());

            m_MoveButton = new ViewportWidgetButton(string.Empty, EditorIcons.Translate32)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Translate (W)",
            };
            m_RotateButton = new ViewportWidgetButton(string.Empty, EditorIcons.Rotate32)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Rotate (E)",
            };
            m_ScaleButton = new ViewportWidgetButton(string.Empty, EditorIcons.Scale32)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Scale (R)",
            };
            m_MoveButton.Clicked += button => { TransformGizmo.ActiveMode = TransformGizmoBase.Mode.Translate; Focus(); };
            m_RotateButton.Clicked += button => { TransformGizmo.ActiveMode = TransformGizmoBase.Mode.Rotate; Focus(); };
            m_ScaleButton.Clicked += button => { TransformGizmo.ActiveMode = TransformGizmoBase.Mode.Scale; Focus(); };
            m_ToolStripItems.Add(toolStrip.AddSeparator());

            ContextMenu spaceMenu = new ContextMenu();
            ContextMenuButton world = spaceMenu.AddButton("World", () => TransformGizmo.ActiveTransformSpace = TransformGizmoBase.TransformSpace.World);
            world.Icon = EditorIcons.Globe32;
            ContextMenuButton local = spaceMenu.AddButton("Local", () => TransformGizmo.ActiveTransformSpace = TransformGizmoBase.TransformSpace.Local);
            local.Icon = EditorIcons.LocalAxes32;
            spaceMenu.VisibleChanged += control =>
            {
                world.Checked = TransformGizmo.ActiveTransformSpace == TransformGizmoBase.TransformSpace.World;
                local.Checked = TransformGizmo.ActiveTransformSpace == TransformGizmoBase.TransformSpace.Local;
            };
            m_ToolStripMenus.Add(spaceMenu);
            m_SpaceButton = new ViewportWidgetButton(string.Empty, EditorIcons.Globe32, spaceMenu)
            {
                Parent = toolStrip, Tag = this,
            };

            ContextMenu pivotMenu = new ContextMenu();
            ContextMenuButton selectionPivot = pivotMenu.AddButton("Selection center",
                () => TransformGizmo.ActivePivot = TransformGizmoBase.PivotType.SelectionCenter);
            selectionPivot.Icon = EditorIcons.PivotSelection32;
            ContextMenuButton objectPivot = pivotMenu.AddButton("Object center",
                () => TransformGizmo.ActivePivot = TransformGizmoBase.PivotType.ObjectCenter);
            objectPivot.Icon = EditorIcons.PivotObject32;
            ContextMenuButton worldPivot = pivotMenu.AddButton("World origin",
                () => TransformGizmo.ActivePivot = TransformGizmoBase.PivotType.WorldOrigin);
            worldPivot.Icon = EditorIcons.PivotWorldOrigin32;
            pivotMenu.VisibleChanged += control =>
            {
                selectionPivot.Checked = TransformGizmo.ActivePivot == TransformGizmoBase.PivotType.SelectionCenter;
                objectPivot.Checked = TransformGizmo.ActivePivot == TransformGizmoBase.PivotType.ObjectCenter;
                worldPivot.Checked = TransformGizmo.ActivePivot == TransformGizmoBase.PivotType.WorldOrigin;
            };
            m_ToolStripMenus.Add(pivotMenu);
            m_PivotButton = new ViewportWidgetButton(string.Empty, EditorIcons.PivotSelection32, pivotMenu)
            {
                Parent = toolStrip, Tag = this,
            };
            m_ToolStripItems.Add(toolStrip.AddSeparator());

            ContextMenu translationMenu = new ContextMenu();
            foreach (float step in new float[] { 1, 5, 10, 25, 50, 100 })
            {
                ContextMenuButton item = translationMenu.AddButton(step.ToString(CultureInfo.InvariantCulture),
                    () => { TransformGizmo.TranslationSnapValue = step; UpdateToolStrip(); });
                item.Tag = step;
            }
            translationMenu.VisibleChanged += control =>
            {
                foreach (ContextMenuItem item in translationMenu.Items)
                {
                    if (item is ContextMenuButton button && button.Tag is float step)
                    {
                        button.Checked = Mathf.NearEqual(step, TransformGizmo.TranslationSnapValue);
                    }
                }
            };
            m_ToolStripMenus.Add(translationMenu);
            m_TranslationStepButton = new ViewportWidgetButton(string.Empty, SpriteHandle.Invalid, translationMenu)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Translation snap step in world units",
            };

            m_RotationSnapButton = new ViewportWidgetButton(string.Empty, EditorIcons.RotateSnap32, autoCheck: true)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Toggle rotation snapping. Ctrl temporarily enables snapping.",
            };
            m_RotationSnapButton.Toggled += button =>
            {
                TransformGizmo.RotationSnapEnabled = button.Checked;
                Focus();
            };
            ContextMenu rotationMenu = new ContextMenu();
            foreach (float step in new float[] { 1, 5, 10, 15, 30, 45, 90 })
            {
                ContextMenuButton item = rotationMenu.AddButton(step.ToString(CultureInfo.InvariantCulture) + "°",
                    () => { TransformGizmo.RotationSnapValue = step; UpdateToolStrip(); });
                item.Tag = step;
            }
            rotationMenu.VisibleChanged += control =>
            {
                foreach (ContextMenuItem item in rotationMenu.Items)
                {
                    if (item is ContextMenuButton button && button.Tag is float step)
                    {
                        button.Checked = Mathf.NearEqual(step, TransformGizmo.RotationSnapValue);
                    }
                }
            };
            m_ToolStripMenus.Add(rotationMenu);
            m_RotationStepButton = new ViewportWidgetButton(string.Empty, SpriteHandle.Invalid, rotationMenu)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Rotation snap step in degrees",
            };

            m_ScaleSnapButton = new ViewportWidgetButton(string.Empty, EditorIcons.ScaleSnap32, autoCheck: true)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Toggle scale snapping. Ctrl temporarily enables snapping.",
            };
            m_ScaleSnapButton.Toggled += button =>
            {
                TransformGizmo.ScaleSnapEnabled = button.Checked;
                Focus();
            };
            ContextMenu scaleMenu = new ContextMenu();
            foreach (float step in new float[] { 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.0f })
            {
                ContextMenuButton item = scaleMenu.AddButton(step.ToString(CultureInfo.InvariantCulture),
                    () => { TransformGizmo.ScaleSnapValue = step; UpdateToolStrip(); });
                item.Tag = step;
            }
            scaleMenu.VisibleChanged += control =>
            {
                foreach (ContextMenuItem item in scaleMenu.Items)
                {
                    if (item is ContextMenuButton button && button.Tag is float step)
                    {
                        button.Checked = Mathf.NearEqual(step, TransformGizmo.ScaleSnapValue);
                    }
                }
            };
            m_ToolStripMenus.Add(scaleMenu);
            m_ScaleStepButton = new ViewportWidgetButton(string.Empty, SpriteHandle.Invalid, scaleMenu)
            {
                Parent = toolStrip, Tag = this, TooltipText = "Scale snap step",
            };
            m_ToolStripItems.AddRange(new Control[]
            {
                m_MoveButton, m_RotateButton, m_ScaleButton, m_SpaceButton, m_PivotButton,
                m_TranslationStepButton, m_RotationSnapButton, m_RotationStepButton, m_ScaleSnapButton, m_ScaleStepButton
            });
            UpdateToolStrip();
        }

        private void UpdateToolStrip()
        {
            m_MoveButton.Checked = TransformGizmo.ActiveMode == TransformGizmoBase.Mode.Translate;
            m_RotateButton.Checked = TransformGizmo.ActiveMode == TransformGizmoBase.Mode.Rotate;
            m_ScaleButton.Checked = TransformGizmo.ActiveMode == TransformGizmoBase.Mode.Scale;
            bool local = TransformGizmo.ActiveTransformSpace == TransformGizmoBase.TransformSpace.Local;
            m_SpaceButton.Icon = local ? EditorIcons.LocalAxes32 : EditorIcons.Globe32;
            m_SpaceButton.TooltipText = local ? "Local coordinates (X)" : "World coordinates (X)";
            switch (TransformGizmo.ActivePivot)
            {
                case TransformGizmoBase.PivotType.ObjectCenter:
                    m_PivotButton.Icon = EditorIcons.PivotObject32;
                    m_PivotButton.TooltipText = "Pivot: object center (P)";
                    break;
                case TransformGizmoBase.PivotType.SelectionCenter:
                    m_PivotButton.Icon = EditorIcons.PivotSelection32;
                    m_PivotButton.TooltipText = "Pivot: selection center (P)";
                    break;
                case TransformGizmoBase.PivotType.WorldOrigin:
                    m_PivotButton.Icon = EditorIcons.PivotWorldOrigin32;
                    m_PivotButton.TooltipText = "Pivot: world origin (P)";
                    break;
            }
            m_RotationSnapButton.Checked = TransformGizmo.RotationSnapEnabled;
            m_ScaleSnapButton.Checked = TransformGizmo.ScaleSnapEnabled;
            string translation = TransformGizmo.TranslationSnapValue.ToString("0.##", CultureInfo.InvariantCulture);
            string rotation = TransformGizmo.RotationSnapValue.ToString("0.##", CultureInfo.InvariantCulture) + "°";
            string scale = TransformGizmo.ScaleSnapValue.ToString("0.##", CultureInfo.InvariantCulture);
            if (m_TranslationStepButton.Text != translation)
            {
                m_TranslationStepButton.Text = translation;
            }
            if (m_RotationStepButton.Text != rotation)
            {
                m_RotationStepButton.Text = rotation;
            }
            if (m_ScaleStepButton.Text != scale)
            {
                m_ScaleStepButton.Text = scale;
            }
        }
    }
}
