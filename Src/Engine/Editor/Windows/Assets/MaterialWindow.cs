using System;
using System.Collections.Generic;
using SE.Editor.GUI;
using SE.GUI;

namespace SE.Editor
{
    /// <summary>
    /// Edits a Shader-referenced material through the native resource API.
    /// </summary>
    public sealed class MaterialWindow : AssetEditorWindowBase<Material>
    {
        private sealed class PropertiesProxy
        {
            [HideInEditor]
            public MaterialWindow Window;

            public MaterialBlendMode BlendMode
            {
                get => Window.Asset.Info().BlendMode;
                set
                {
                    MaterialInfo info = Window.Asset.Info();
                    info.BlendMode = value;
                    Window.ApplyInfo(info);
                }
            }

            public MaterialShadingModel ShadingModel
            {
                get => Window.Asset.Info().ShadingModel;
                set
                {
                    MaterialInfo info = Window.Asset.Info();
                    info.ShadingModel = value;
                    Window.ApplyInfo(info);
                }
            }

            public CullMode CullMode
            {
                get => Window.Asset.Info().CullMode;
                set
                {
                    MaterialInfo info = Window.Asset.Info();
                    info.CullMode = value;
                    Window.ApplyInfo(info);
                }
            }

            public bool Wireframe
            {
                get => (Window.Asset.Info().FeaturesFlags & MaterialFeatures.Wireframe) != 0;
                set => SetFeature(MaterialFeatures.Wireframe, value);
            }

            public bool DisableDepthTest
            {
                get => (Window.Asset.Info().FeaturesFlags & MaterialFeatures.DisableDepthTest) != 0;
                set => SetFeature(MaterialFeatures.DisableDepthTest, value);
            }

            public bool DisableDepthWrite
            {
                get => (Window.Asset.Info().FeaturesFlags & MaterialFeatures.DisableDepthWrite) != 0;
                set => SetFeature(MaterialFeatures.DisableDepthWrite, value);
            }

            private void SetFeature(MaterialFeatures flag, bool value)
            {
                MaterialInfo info = Window.Asset.Info();
                info.FeaturesFlags = value ? info.FeaturesFlags | flag : info.FeaturesFlags & ~flag;
                Window.ApplyInfo(info);
            }
        }

        /// <summary>
        /// The existing property editors read and write parameters by identity, never by display name.
        /// </summary>
        private sealed class ParameterValues : ValueContainer
        {
            private readonly MaterialWindow m_Window;
            private readonly Guid m_Id;

            public ParameterValues(MaterialWindow window, Guid id, Type type) : base(type)
            {
                m_Window = window;
                m_Id = id;
                MaterialParameter parameter = window.Asset.GetParameter(id);
                Add(parameter != null ? parameter.Value : null);
            }

            public override void Refresh(ValueContainer instanceValues)
            {
                if (m_Window.CanEditMaterial)
                {
                    MaterialParameter parameter = m_Window.Asset.GetParameter(m_Id);
                    this[0] = parameter != null ? parameter.Value : null;
                }
            }

            public override void Set(ValueContainer instanceValues, object value)
            {
                MaterialParameter parameter = m_Window.CanEditMaterial ? m_Window.Asset.GetParameter(m_Id) : null;
                if (parameter != null && parameter.IsPublic && parameter.TrySetValue(value) == MaterialParameterSetResult.Success)
                {
                    parameter.IsOverride = true;
                    this[0] = parameter.Value;
                    m_Window.m_Error = null;
                    m_Window.MarkAsEdited();
                }
                else
                {
                    m_Window.m_Error = "Cannot edit this parameter. Its type or Shader declaration may have changed.";
                    Refresh(instanceValues);
                }
            }

            public override void Set(ValueContainer instanceValues, ValueContainer values) => Set(instanceValues, values[0]);
            public override void Set(ValueContainer instanceValues) => Set(instanceValues, this[0]);
        }

        private sealed class PropertiesEditor : GenericEditor
        {
            private AssetPicker m_Shader;
            private ComboBox m_Domain;
            private bool m_Refreshing;
            private MaterialWindow m_Window;

            public override void Initialize(LayoutElementsContainer layout)
            {
                m_Window = ((PropertiesProxy)Values[0]).Window;
                if (!m_Window.CanEditMaterial)
                {
                    return;
                }
                layout.Label("Shader");
                m_Shader = layout.Custom<AssetPicker>().CustomControl;
                m_Shader.Validator.AssetType = typeof(Shader);
                m_Shader.SelectedItemChanged += OnShaderChanged;

                layout.Header("Render Settings");
                layout.Label("Domain");
                m_Domain = layout.Custom<ComboBox>().CustomControl;
                m_Domain.Height = ComboBox.DefaultHeight;
                foreach (string enumName in typeof(MaterialDomain).GetEnumNames())
                {
                    if (enumName == "MAX")
                    {
                        continue;
                    }
                    m_Domain.Items.Add(enumName);
                }
                m_Domain.SelectedIndexChanged += OnDomainChanged;

                layout.Property("Blend Mode", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.BlendMode)), Values));
                layout.Property("Shading Model", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.ShadingModel)), Values));
                layout.Property("Cull Mode", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.CullMode)), Values));
                layout.Property("Disable Depth Test", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.DisableDepthTest)), Values));
                layout.Property("Disable Depth Write", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.DisableDepthWrite)), Values));
                layout.Property("Wireframe", new ValueContainer(typeof(PropertiesProxy).GetProperty(nameof(PropertiesProxy.Wireframe)), Values));

                layout.Header("Parameters");
                foreach ((Guid id, string name, MaterialParameterType type, bool isPublic) in m_Window.m_Parameters)
                {
                    if (!isPublic)
                    {
                        continue;
                    }

                    Type valueType = type switch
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
                    if (valueType != null)
                    {
                        layout.Property(name, new ParameterValues(m_Window, id, valueType));
                    }
                    else
                    {
                        layout.Label(name + " (unsupported parameter type)");
                    }
                }
            }

            private void OnShaderChanged()
            {
                if (m_Refreshing || !m_Window.CanEditMaterial)
                {
                    return;
                }
                Shader shader = m_Shader.Validator.SelectedAsset as Shader;
                if (shader == null || !m_Window.Asset.SetShaderReference(shader))
                {
                    m_Window.m_Error = "Cannot use this Shader. See the output log for its required Programs.";
                    return;
                }
                m_Window.m_Error = null;
                m_Window.m_RefreshProperties = true;
                m_Window.MarkAsEdited();
            }

            private void OnDomainChanged(ComboBox combo)
            {
                if (m_Refreshing || !m_Window.CanEditMaterial || combo.SelectedIndex < 0)
                {
                    return;
                }
                MaterialInfo info = m_Window.Asset.Info();
                info.Domain = Enum.Parse<MaterialDomain>(combo.SelectedIndex.ToString());
                m_Window.ApplyInfo(info);
            }

            internal override void RefreshInternal()
            {
                // Native reload callbacks may run off the GUI thread. Never read old parameter data while loading.
                if (m_Window != null && m_Window.CanEditMaterial)
                {
                    base.RefreshInternal();
                }
            }

            public override void Refresh()
            {
                base.Refresh();
                if (m_Shader == null || !m_Window.CanEditMaterial)
                {
                    return;
                }
                m_Refreshing = true;
                try
                {
                    m_Shader.Validator.SelectedAsset = m_Window.Asset.GetShaderReference();
                    m_Domain.SelectedIndex = (int)m_Window.Asset.Info().Domain;
                }
                finally
                {
                    m_Refreshing = false;
                }
            }
        }

        private readonly List<(Guid Id, string Name, MaterialParameterType Type, bool IsPublic)> m_Parameters = new();
        private readonly CustomEditorPresenter m_Presenter;
        private readonly PropertiesProxy m_Properties;
        private readonly MaterialPreview m_Preview;
        private readonly Label m_Status;
        private readonly ToolStripButton m_Save;
        private bool m_WasReady;
        private bool m_RefreshProperties;
        private string m_Error;

        private bool CanEditMaterial => m_Asset != null && m_Asset.IsLoaded() && m_Asset.IsReady() && !m_Asset.IsGraphShader() && !m_IsImporting && !m_IsWaitingForLoaded;

        public MaterialWindow(Editor editor, AssetItem item) : base(editor, item)
        {
            m_Save = m_Toolstrip.AddButton("Save", Save);
            m_Save.Enabled = false;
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
            m_Presenter = new CustomEditorPresenter { OverrideEditor = new PropertiesEditor() };
            m_Presenter.Panel.Parent = properties;
        }

        private void ApplyInfo(MaterialInfo info)
        {
            if (!CanEditMaterial || !m_Asset.SetInfo(info))
            {
                m_Error = "Cannot apply these settings. The Shader must provide the Programs required by this material.";
                return;
            }
            m_Error = null;
            m_RefreshProperties = true;
            MarkAsEdited();
        }

        public override void OnUpdate()
        {
            base.OnUpdate();
            bool ready = CanEditMaterial;
            m_Save.Enabled = ready && IsEdited;
            if (ready)
            {
                bool changed = m_Parameters.Count != m_Asset.GetParametersCount();
                if (!changed)
                {
                    for (int i = 0; i < m_Parameters.Count; i++)
                    {
                        MaterialParameter parameter = m_Asset.GetParameter(i);
                        if (parameter == null || m_Parameters[i] != (parameter.ParameterID, parameter.Name, parameter.ParameterType, parameter.IsPublic))
                        {
                            changed = true;
                            break;
                        }
                    }
                }
                if (!m_WasReady || changed || m_RefreshProperties)
                {
                    m_RefreshProperties = false;
                    m_Parameters.Clear();
                    for (int i = 0; i < m_Asset.GetParametersCount(); i++)
                    {
                        MaterialParameter parameter = m_Asset.GetParameter(i);
                        if (parameter != null)
                        {
                            m_Parameters.Add((parameter.ParameterID, parameter.Name, parameter.ParameterType, parameter.IsPublic));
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
            m_Status.Text = m_Error ?? (m_Asset == null ? "Loading material..." : m_Asset.LastLoadFailed() ? "Material load failed. See the output log." :
                m_Asset.IsLoaded() && m_Asset.IsGraphShader() ? "Only Shader-referenced materials can be edited here." : ready ? "Shader-referenced material" : "Loading material or its Shader...");
        }

        public override void Save()
        {
            if (!CanEditMaterial || !IsEdited)
            {
                return;
            }
            if (m_Asset.Save())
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
