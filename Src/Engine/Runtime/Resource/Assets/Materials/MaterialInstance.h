#pragma once

#include "Runtime/Resource/Assets/Materials/MaterialBase.h"

namespace SE
{
    /// <summary>
    /// Instance of the <seealso cref="Material" /> with custom set of material parameter values.
    /// </summary>
    SE_CLASS(Reflect, API(NoSpawn))
    class SE_API_RUNTIME MaterialInstance : public MaterialBase
    {
        SE_DEFINE_CLASS(MaterialInstance, MaterialBase);
        ASSET_HEADER(MaterialInstance);
    private:
        MaterialBase* m_BaseMaterial = nullptr;

    public:
        /// <summary>
        /// Gets the base material. If value gets changed parameters collection is restored to the default values of the new material.
        /// </summary>
        /// Returns a borrowed reference, or null if unassigned. Does not wait for loading.
        SE_FUNCTION(API())
        FORCE_INLINE MaterialBase* GetBaseMaterial() const
        {
            return m_BaseMaterial;
        }

        /// <summary>
        /// Sets the base material. If value gets changed parameters collection is restored to the default values of the new material.
        /// </summary>
        /// <param name="baseMaterial">The base material.</param>
        SE_FUNCTION(API())
        void SetBaseMaterial(MaterialBase* baseMaterial);

        ShaderProgramInstance* GetProgram() override;

        bool IsGraphShader() const override { return m_BaseMaterial ? m_BaseMaterial->IsGraphShader() : false; };

#if SE_EDITOR

        /// <summary>
        /// Saves this asset to the file. Supported only in Editor.
        /// </summary>
        /// <remarks>If you use saving with the GPU mesh data then the call has to be provided from the thread other than the main game thread.</remarks>
        /// <param name="path">The custom asset path to use for the saving. Use empty value to save this asset to its own storage location. Can be used to duplicate asset. Must be specified when saving virtual asset.</param>
        /// <returns>False if cannot save data, otherwise true.</returns>
        SE_FUNCTION(API())
        bool Save(const StringView& path = StringView::Empty);

#endif

    private:
        void OnBaseSet();
        void OnBaseUnset();
        void OnBaseUnloaded(Asset* p);
        void OnBaseParamsChanged();

    public:
        // [MaterialBase]
        bool IsMaterialInstance() const override;

#if SE_EDITOR
        void GetReferences(List<UID>& output) const override;
#endif

        // [IMaterial]
        const MaterialInfo& GetInfo() const override;
        GPUShader*      GetShader() const override;
        bool IsReady() const override;
        DrawPass GetDrawModes() const override;
        bool CanUseLightmap() const override;
        bool CanUseInstancing(InstancingHandler& handler) const override;
        void Bind(BindParameters& params) override;

    protected:
        // [MaterialBase]
        LoadResult load() override;
        void Unload(bool isReloading) override;
        AssetChunksFlag GetChunksToPreload() const override;
    };
} // SE
