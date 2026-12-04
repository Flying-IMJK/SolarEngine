using SE.GUI;

namespace SE.Editor.GUI
{
    /// <summary>Uses the existing model viewport for Surface materials and Render2D for GUI materials.</summary>
    public sealed class MaterialPreview : ModelPreview
    {
        private MaterialBase m_Material;

        public MaterialBase Material
        {
            get => m_Material;
            set
            {
                m_Material = value;
                bool surface = value != null && value.IsLoaded() && value.IsReady() && value.Info().Domain == MaterialDomain.Surface;
                PreviewModel.IsActive = surface;
                Model model = Model;
                if (model != null && model.IsLoaded())
                {
                    for (int i = 0; i < model.GetMaterialSlotsCount(); i++)
                    {
                        PreviewModel.SetMaterial(i, surface ? value : null);
                    }
                }
            }
        }

        public MaterialPreview() : this(null)
        {
        }

        public MaterialPreview(ToolStrip toolStrip) : base(toolStrip)
        {
            Model = AssetContent.LoadAsync<Model>(FileSystem.CombinePaths(EngineContext.ProjectCacheFolder, "Assets/Models/Sphere.sge"));
            PreviewModel.IsActive = false;
        }

        public bool CanPreview(MaterialBase material)
        {
            if (material == null || !material.IsLoaded() || !material.IsReady())
            {
                return false;
            }
            for (int i = 0; i < material.GetParametersCount(); i++)
            {
                MaterialParameter parameter = material.GetParameter(i);
                MaterialBase owner = material;
                while (owner is MaterialInstance instance && parameter != null && !parameter.IsOverride)
                {
                    owner = instance.GetBaseMaterial();
                    parameter = owner != null && owner.IsLoaded() ? owner.GetParameter(parameter.ParameterID) : null;
                }
                if (parameter != null && parameter.AssetValue is TextureBase texture && (!texture.IsLoaded() || texture.GetResidentMipLevels() == 0))
                {
                    return false;
                }
            }
            if (material.Info().Domain == MaterialDomain.GUI)
            {
                return true;
            }
            return material.Info().Domain == MaterialDomain.Surface && Model != null && Model.IsLoaded() && Model.LoadedLODs > 0;
        }

        public override bool GetHasLoadedAssets() => CanPreview(m_Material) && (m_Material.Info().Domain == MaterialDomain.GUI || base.GetHasLoadedAssets());

        protected override bool CanSkipRendering()
        {
            return !CanPreview(m_Material) || m_Material.Info().Domain == MaterialDomain.GUI || base.CanSkipRendering();
        }

        public override void Draw()
        {
            if (CanPreview(m_Material) && m_Material.Info().Domain == MaterialDomain.GUI)
            {
                Render2D.DrawMaterial(m_Material, new Rectangle(Float2.Zero, Size));
                return;
            }
            base.Draw();
            if (!CanPreview(m_Material))
            {
                string message = Model != null && Model.LastLoadFailed() ? "Cannot load the preview sphere." : "Waiting for material preview...";
                Render2D.DrawText(Style.Current.FontMedium, message, new Rectangle(new Float2(8), Size), Color.White);
            }
        }

        public override void Update(float deltaTime)
        {
            // The sphere can finish loading after the material was selected.
            Material = m_Material;
            base.Update(deltaTime);
        }

        public override void OnDestroy()
        {
            if (IsDisposing)
            {
                return;
            }
            Material = null;
            base.OnDestroy();
        }
    }
}
