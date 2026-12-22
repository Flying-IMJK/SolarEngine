using System;
using System.Collections.Generic;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>
    /// Edits material and instance parameters through the native resource API.
    /// </summary>
    public sealed class MaterialWindow : AssetEditorWindowBase<MaterialBase>
    {
        private sealed class PropertiesProxy
        {
            [HideInEditor]
            public MaterialWindow Window;
        }

        /// <summary>
        /// The existing property editors read and write parameters by identity, never by display name.
        /// </summary>
        internal sealed class ParameterValues : ValueContainer
        {
            private readonly Func<MaterialBase> m_GetMaterial;
            private readonly Action<string> m_OnEdit;
            private readonly Guid m_Id;
            private readonly Undo m_Undo;
            private readonly WaterBody m_Water;

            internal override UndoBlock BeginUndo(Undo stack)
            {
                MaterialBase material = m_GetMaterial();
                MaterialParameter parameter = material?.GetParameter(m_Id);
                if (parameter == null)
                {
                    return null;
                }
                MaterialAction action = new(material, parameter, m_Water);
                return new UndoBlock(stack, () => action.Finish(m_GetMaterial()));
            }

            public ParameterValues(Func<MaterialBase> getMaterial, Action<string> onEdit, Guid id, Type type, Undo undo, WaterBody water = null) : base(type)
            {
                m_GetMaterial = getMaterial;
                m_OnEdit = onEdit;
                m_Id = id;
                m_Undo = undo;
                m_Water = water;
                Add(null);
                Refresh(null);
            }

            internal static Type GetValueType(MaterialParameterType type)
            {
                return type switch
                {
                    MaterialParameterType.Bool => typeof(bool),
                    MaterialParameterType.Integer => typeof(int),
                    MaterialParameterType.Float => typeof(float),
                    MaterialParameterType.Vector2 => typeof(Float2),
                    MaterialParameterType.Vector3 => typeof(Float3),
                    MaterialParameterType.Vector4 => typeof(Float4),
                    MaterialParameterType.Color => typeof(Color),
                    MaterialParameterType.Matrix => typeof(Matrix),
                    MaterialParameterType.Texture => typeof(Texture),
                    MaterialParameterType.NormalMap => typeof(Texture),
                    MaterialParameterType.CubeTexture => typeof(CubeTexture),
                    _ => null,
                };
            }

            public override void Refresh(ValueContainer instanceValues)
            {
                MaterialBase material = m_GetMaterial();
                if (material != null)
                {
                    MaterialParameter parameter = material.GetParameter(m_Id);
                    // The instance stores a snapshot; display the effective parent value while inheritance is enabled.
                    while (material is MaterialInstance instance && parameter != null && !parameter.IsOverride)
                    {
                        material = instance.GetBaseMaterial();
                        if (material == null || !material.IsLoaded())
                        {
                            return;
                        }
                        parameter = material.GetParameter(m_Id);
                    }
                    if (parameter != null)
                    {
                        this[0] = parameter.Value;
                    }
                }
            }

            public override void Set(ValueContainer instanceValues, object value)
            {
                MaterialParameter parameter = m_GetMaterial()?.GetParameter(m_Id);
                if (parameter != null && parameter.IsPublic && parameter.TrySetValue(value) == MaterialParameterSetResult.Success)
                {
                    parameter.IsOverride = true;
                    this[0] = parameter.Value;
                    m_OnEdit(null);
                }
                else
                {
                    m_OnEdit("Cannot edit this parameter. Its type or material declaration may have changed.");
                    Refresh(instanceValues);
                }
            }

            public bool SetOverride(bool enabled)
            {
                MaterialBase material = m_GetMaterial();
                MaterialParameter parameter = material?.GetParameter(m_Id);
                if (parameter == null)
                {
                    return false;
                }
                MaterialAction action = new(material, parameter, m_Water);
                using UndoBlock edit = new(m_Undo, () => action.Finish(m_GetMaterial()));
                Refresh(null);
                if (enabled && !parameter.IsOverride && parameter.TrySetValue(this[0]) != MaterialParameterSetResult.Success)
                {
                    m_OnEdit("Cannot copy the inherited parameter value.");
                    return false;
                }
                parameter.IsOverride = enabled;
                m_OnEdit(null);
                Refresh(null);
                return true;
            }

            public override void Set(ValueContainer instanceValues, ValueContainer values) => Set(instanceValues, values[0]);
            public override void Set(ValueContainer instanceValues) => Set(instanceValues, this[0]);
        }

        internal sealed class ParameterEnumEditor : CustomEditor
        {
            private readonly string[] m_Names;
            private readonly int[] m_Values;
            private ComboBox m_Selector;

            public ParameterEnumEditor(string[] names, int[] values)
            {
                m_Names = names;
                m_Values = values;
            }

            public override DisplayStyle Style => DisplayStyle.Inline;

            public override void Initialize(LayoutElementsContainer layout)
            {
                m_Selector = layout.Custom<ComboBox>().CustomControl;
                m_Selector.Items.AddRange(m_Names);
                m_Selector.SelectedIndexChanged += selector =>
                {
                    if (selector.SelectedIndex >= 0)
                    {
                        SetValue(m_Values[selector.SelectedIndex]);
                    }
                };
            }

            public override void Refresh()
            {
                base.Refresh();
                if (Values[0] is int value)
                {
                    m_Selector.SelectedIndex = Array.IndexOf(m_Values, value);
                }
            }
        }

        private sealed class PropertiesEditor : GenericEditor
        {
            private MaterialWindow m_Window;
            private readonly Dictionary<Guid, CheckablePropertyNameLabel> m_Overrides = new();
            private readonly List<(ShaderMacroGroup Group, ComboBox Selector, CheckablePropertyNameLabel Label)> m_VariantSelectors = new();
            private bool m_Refreshing;

            private MaterialBase GetEditableMaterial()
            {
                if (!m_Window.CanEditMaterial)
                {
                    return null;
                }
                return m_Window.Asset;
            }

            private void OnParameterEdited(string error)
            {
                m_Window.m_Error = error;
            }

            public override void Initialize(LayoutElementsContainer layout)
            {
                m_Window = ((PropertiesProxy)Values[0]).Window;
                if (!m_Window.CanEditMaterial)
                {
                    return;
                }
                m_Overrides.Clear();
                m_VariantSelectors.Clear();
                MaterialBase material = m_Window.Asset;
                MaterialInstance instance = material as MaterialInstance;
                if (instance != null)
                {
                    AssetPicker parent = layout.AddPropertyItem("Parent Material").Custom<AssetPicker>().CustomControl;
                    parent.CanEdit = false;
                    parent.Validator.AssetType = typeof(MaterialBase);
                    parent.Validator.UseAssetID = true;
                    parent.Validator.SelectedID = instance.GetBaseMaterial()?.ID ?? Guid.Empty;
                }
                if (m_Window.m_VariantGroups.Length > 0)
                {
                    layout.Header("Variants");
                    foreach (ShaderMacroGroup group in m_Window.m_VariantGroups)
                    {
                        CheckablePropertyNameLabel label = null;
                        if (instance != null)
                        {
                            label = new CheckablePropertyNameLabel(group.Name);
                            label.CheckBox.Checked = instance.IsVariantOverridden(group.Name);
                            label.CheckChanged += changed =>
                            {
                                if (m_Refreshing || !m_Window.CanEditMaterial)
                                {
                                    return;
                                }
                                MaterialAction action = new(instance, group.Name);
                                using UndoBlock edit = new(m_Window.Undo, () => action.Finish(instance));
                                bool applied = changed.CheckBox.Checked
                                    ? instance.SetVariantSelection(group.Name, instance.GetVariantSelection(group.Name))
                                    : instance.ClearVariantOverride(group.Name);
                                if (applied)
                                {
                                    m_Window.m_Error = null;
                                }
                                else
                                {
                                    m_Refreshing = true;
                                    changed.CheckBox.Checked = instance.IsVariantOverridden(group.Name);
                                    m_Refreshing = false;
                                    m_Window.m_Error = "Cannot change this material variant override.";
                                }
                            };
                        }
                        ComboBox selector = (label == null ? layout.AddPropertyItem(group.Name) : layout.AddPropertyItem(label)).Custom<ComboBox>().CustomControl;
                        label?.UpdateStyle();
                        // Keep the original member names for selection and serialization.
                        string[] variantGroup = group.GetMembers();
                        foreach (string member in variantGroup)
                        {
                            selector.Items.Add(member == "_" ? "Off" : member);
                        }
                        selector.SelectedIndex = Array.IndexOf(group.GetMembers(), material.GetVariantSelection(group.Name));
                        selector.SelectedIndexChanged += combo =>
                        {
                            if (m_Refreshing || !m_Window.CanEditMaterial || combo.SelectedIndex < 0 || label?.CheckBox.Checked == false)
                            {
                                return;
                            }
                            MaterialAction action = new(material, group.Name);
                            using UndoBlock edit = new(m_Window.Undo, () => action.Finish(material));
                            if (material.SetVariantSelection(group.Name, variantGroup[combo.SelectedIndex]))
                            {
                                m_Window.m_Error = null;
                            }
                            else
                            {
                                m_Window.m_Error = "Cannot change this material variant.";
                            }
                        };
                        m_VariantSelectors.Add((group, selector, label));
                    }
                }
                layout.Header("Parameters");
                Dictionary<string, GroupElement> parameterGroups = new();
                foreach ((Guid id, string name, string groupName, MaterialParameterType type, bool isPublic, string typeName, string[] enumNames, int[] enumValues) in m_Window.m_Parameters)
                {
                    if (!isPublic)
                    {
                        continue;
                    }
                    LayoutElementsContainer parameterLayout = layout;
                    if (!string.IsNullOrEmpty(groupName))
                    {
                        if (!parameterGroups.TryGetValue(groupName, out GroupElement group))
                        {
                            group = layout.Group(groupName);
                            parameterGroups.Add(groupName, group);
                        }
                        parameterLayout = group;
                    }

                    MaterialParameter parameter = m_Window.Asset.GetParameter(id);
                    Type valueType = ParameterValues.GetValueType(type);
                    if (valueType == null)
                    {
                        parameterLayout.Label(name + " (unsupported parameter type)");
                        continue;
                    }
                    ParameterValues values = new ParameterValues(GetEditableMaterial, OnParameterEdited, id, valueType, m_Window.Undo);
                    CheckablePropertyNameLabel label = null;
                    if (m_Window.Asset.IsMaterialInstance())
                    {
                        label = new CheckablePropertyNameLabel(name);
                        label.CheckBox.Checked = parameter.IsOverride;
                        label.CheckChanged += changed =>
                        {
                            if (m_Refreshing)
                            {
                                return;
                            }
                            if (!values.SetOverride(changed.CheckBox.Checked))
                            {
                                m_Refreshing = true;
                                changed.CheckBox.Checked = m_Window.Asset.GetParameter(id)?.IsOverride ?? false;
                                m_Refreshing = false;
                            }
                        };
                        m_Overrides.Add(id, label);
                        label.UpdateStyle();
                    }

                    CustomEditor editor = null;
                    if (enumValues.Length > 0)
                    {
                        editor = new ParameterEnumEditor(enumNames, enumValues);
                    }
                    if (label == null)
                    {
                        parameterLayout.Property(name, values, editor);
                    }
                    else
                    {
                        parameterLayout.AddPropertyItem(label).Property(name, values, editor);
                    }
                }
            }

            public override void Refresh()
            {
                base.Refresh();
                if (m_Window == null || !m_Window.CanEditMaterial)
                {
                    return;
                }
                m_Refreshing = true;
                try
                {
                    foreach (KeyValuePair<Guid, CheckablePropertyNameLabel> entry in m_Overrides)
                    {
                        entry.Value.CheckBox.Checked = m_Window.Asset.GetParameter(entry.Key)?.IsOverride ?? false;
                        entry.Value.UpdateStyle();
                    }
                    foreach ((ShaderMacroGroup group, ComboBox selector, CheckablePropertyNameLabel label) in m_VariantSelectors)
                    {
                        if (label != null && m_Window.Asset is MaterialInstance instance)
                        {
                            label.CheckBox.Checked = instance.IsVariantOverridden(group.Name);
                            label.UpdateStyle();
                        }
                        selector.SelectedIndex = Array.IndexOf(group.GetMembers(), m_Window.Asset.GetVariantSelection(group.Name));
                    }
                }
                finally
                {
                    m_Refreshing = false;
                }
            }

            internal override void RefreshInternal()
            {
                // Native reload callbacks may run off the GUI thread. Never read old parameter data while loading.
                if (m_Window != null && m_Window.CanEditMaterial)
                {
                    base.RefreshInternal();
                }
            }
        }

        private readonly List<(Guid Id, string Name, string Group, MaterialParameterType Type, bool IsPublic, string TypeName,
            string[] EnumNames, int[] EnumValues)> m_Parameters = new();
        private ShaderMacroGroup[] m_VariantGroups = Array.Empty<ShaderMacroGroup>();
        private readonly CustomEditorPresenter m_Presenter;
        private readonly PropertiesProxy m_Properties;
        private readonly MaterialPreview m_Preview;
        private readonly Label m_Status;
        private readonly ToolStripButton m_Save;
        private readonly ToolStripButton m_Reimport;
        private bool m_WasReady;
        private string m_Error;

        private bool CanEditMaterial => m_Asset != null && m_Asset.IsLoaded() && m_Asset.IsReady() &&
            (m_Asset.IsMaterialInstance() || !m_Asset.IsGraphShader()) && !m_IsImporting && !m_IsWaitingForLoaded;

        public MaterialWindow(Editor editor, AssetItem item) : base(editor, item)
        {
            m_Save = m_Toolstrip.AddButton("Save", Save);
            m_Save.Enabled = false;
            m_Reimport = m_Toolstrip.AddButton("Reimport", () =>
            {
                Save();
                if (IsEdited)
                {
                    return;
                }
                if (m_Asset is Material && m_Item is BinaryAssetItem binary)
                {
                    Editor.Importing.Reimport(binary, skipSettingsDialog: false);
                }
            });
            SplitPanel split = new SplitPanel(Orientation.Horizontal, ScrollBars.None, ScrollBars.None)
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(0, 0, m_Toolstrip.Bottom, 0),
                SplitterValue = 0.45f,
                Parent = this,
            };
            m_Preview = new MaterialPreview(m_Toolstrip)
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = Margin.Zero,
                Parent = split.Panel1,
            };
            m_Status = new Label
            {
                AnchorPreset = AnchorPresets.HorizontalStretchTop,
                Offsets = new Margin(4, 4, 0, 56),
                Wrapping = TextWrapping.WrapWords,
                HorizontalAlignment = TextAlignment.Near,
                Parent = split.Panel2,
            };
            Panel properties = new Panel(ScrollBars.Vertical)
            {
                AnchorPreset = AnchorPresets.StretchAll,
                Offsets = new Margin(0, 0, 60, 0),
                Parent = split.Panel2,
            };
            m_Properties = new PropertiesProxy { Window = this };
            m_Presenter = new CustomEditorPresenter { Undo = Undo, OverrideEditor = new PropertiesEditor() };
            m_Presenter.Panel.Parent = properties;
        }

        public override void OnUpdate()
        {
            base.OnUpdate();
            bool ready = CanEditMaterial;
            m_Save.Enabled = ready && IsEdited;
            if (ready)
            {
                ShaderMacroGroup[] variantGroups = m_Asset.VariantGroups() ?? Array.Empty<ShaderMacroGroup>();
                bool changed = m_Parameters.Count != m_Asset.GetParametersCount() || m_VariantGroups.Length != variantGroups.Length;
                for (int i = 0; !changed && i < variantGroups.Length; i++)
                {
                    ShaderMacroGroup previous = m_VariantGroups[i];
                    ShaderMacroGroup current = variantGroups[i];
                    changed = previous.Name != current.Name || previous.DefaultMember != current.DefaultMember || !previous.GetMembers().AsSpan().SequenceEqual(current.GetMembers());
                }
                if (!changed)
                {
                    for (int i = 0; i < m_Parameters.Count; i++)
                    {
                        MaterialParameter parameter = m_Asset.GetParameter(i);
                        if (parameter == null || m_Parameters[i].Id != parameter.ParameterID || m_Parameters[i].Name != parameter.Name ||
                            m_Parameters[i].Group != parameter.Group || m_Parameters[i].Type != parameter.ParameterType ||
                            m_Parameters[i].IsPublic != parameter.IsPublic || m_Parameters[i].TypeName != parameter.TypeName ||
                            (parameter.ParameterType == MaterialParameterType.Integer &&
                             (!m_Parameters[i].EnumNames.AsSpan().SequenceEqual(parameter.GetEnumNames()) ||
                              !m_Parameters[i].EnumValues.AsSpan().SequenceEqual(parameter.GetEnumValues()))))
                        {
                            changed = true;
                            break;
                        }
                    }
                }
                if (!m_WasReady || changed)
                {
                    m_Parameters.Clear();
                    m_VariantGroups = variantGroups;
                    for (int i = 0; i < m_Asset.GetParametersCount(); i++)
                    {
                        MaterialParameter parameter = m_Asset.GetParameter(i);
                        if (parameter != null)
                        {
                            string[] enumNames = Array.Empty<string>();
                            int[] enumValues = Array.Empty<int>();
                            if (parameter.ParameterType == MaterialParameterType.Integer)
                            {
                                enumNames = parameter.GetEnumNames() ?? Array.Empty<string>();
                                enumValues = parameter.GetEnumValues() ?? Array.Empty<int>();
                            }
                            m_Parameters.Add((parameter.ParameterID, parameter.Name, parameter.Group, parameter.ParameterType, parameter.IsPublic,
                                parameter.TypeName, enumNames, enumValues));
                        }
                    }
                    m_Presenter.Deselect();
                    m_Presenter.Select(m_Properties);
                }
            }
            else if (m_WasReady)
            {
                m_Presenter.Deselect();
            }
            m_Preview.Material = ready ? m_Asset : null;
            m_WasReady = ready;
            bool isInstance = m_Asset != null && m_Asset.IsMaterialInstance();
            string sourcePath = isInstance ? null : m_Asset?.GetImportPath();

            m_Reimport.Visible = !isInstance;
            m_Reimport.Enabled = !isInstance && !m_IsImporting && !string.IsNullOrEmpty(sourcePath);
            if (m_Error != null)
            {
                m_Status.Text = m_Error;
            }
            else if (m_Asset == null)
            {
                m_Status.Text = "Loading material...";
            }
            else if (m_Asset.LastLoadFailed())
            {
                m_Status.Text = "Material load failed. See the output log.";
            }
            else if (m_Asset is MaterialInstance orphan && orphan.IsLoaded() && orphan.GetBaseMaterial() == null)
            {
                m_Status.Text = "The parent Material is unavailable.";
            }
            else if (m_Asset is Material && m_Asset.IsLoaded() && m_Asset.IsGraphShader())
            {
                m_Status.Text = "Only file materials can be edited here.";
            }
            else if (ready)
            {
                m_Status.Text = isInstance ? "Material Instance" : "Material";
            }
            else
            {
                m_Status.Text = "Loading material...";
            }
        }

        protected override void OnAssetLoaded()
        {
            if (!m_LastImportFailed)
            {
                m_Presenter.Deselect();
                m_WasReady = false;
                m_Error = null;
            }
            base.OnAssetLoaded();
        }

        internal override Undo PrepareUndo()
        {
            m_Presenter.FinishEditing();
            return Undo;
        }

        public override void Save()
        {
            m_Presenter.FinishEditing();
            if (!CanEditMaterial || !IsEdited)
            {
                return;
            }
            bool saved = m_Asset switch
            {
                Material material => material.Save(),
                MaterialInstance instance => instance.Save(string.Empty),
                _ => false,
            };
            if (saved)
            {
                ClearEditedFlag();
                m_Error = null;
                m_Item.RefreshThumbnail();
            }
            else
            {
                m_Error = "Cannot save this material. See the output log.";
            }
        }

        protected override bool OnClosing(ClosingReason reason)
        {
            m_Presenter.FinishEditing();
            bool cancel = base.OnClosing(reason);
            if (!cancel && reason == ClosingReason.User && IsEdited && m_Asset != null && System.IO.File.Exists(m_Item.Path))
            {
                // A successful save clears IsEdited; reaching here means the user discarded live native edits.
                m_Presenter.Deselect();
                m_Preview.Material = null;
                m_Asset.Reload();
                ClearEditedFlag();
            }
            return cancel;
        }

        protected override void UnlinkItem()
        {
            m_Presenter.Deselect();
            m_Preview.Material = null;
            base.UnlinkItem();
        }
    }
}
