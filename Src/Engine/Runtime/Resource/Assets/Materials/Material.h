#pragma once

#include <Runtime/Resource/Assets/Materials/IShaderAsset.h>
#include <Runtime/Resource/Assets/Materials/MaterialBase.h>
#include <Runtime/ShaderCompilation/Slang/ShaderVariantPlanner.h>

namespace SE
{
    class MaterialGenerator;
    class MaterialShader;

    #define MATERIAL_VERSION 1

    // <summary>
    /// Material asset that contains shader for rendering models on the GPU.
    /// </summary>
    SE_CLASS(Reflect, API(NoSpawn))
    class SE_API_RUNTIME Material final : public MaterialBase, public IShaderAsset
    {
        SE_DEFINE_CLASS(Material, MaterialBase);
        ASSET_HEADER(Material);
        friend class MaterialGenerator;
        friend class MaterialInstance;
    private:
        MaterialShader*       m_MaterialShader = nullptr;
        ShaderStorage::Header m_ShaderHeader;
        List<ShaderMacroGroup> m_VariantGroups;
        ShaderVariants         m_Variants;

    public:
        ~Material() override;
        

        String GetVariantSelection(const StringView& group) const override;
        bool SetVariantSelection(const StringView& group, const StringView& member) override;
        List<ShaderMacroGroup>& GetVariantGroups() override { return m_VariantGroups; };
        
        bool IsGraphShader() const override { return m_ShaderHeader.Material.GraphVersion != -1; }

        uint32 GetSerializedVersion() const override;

#if SE_EDITOR
        // [ShaderAssetBase]
        void InitCompilationRequest(ShaderCompileRequest& request, StringAnsi& preamble) override;

        // Internal compilation saves may run before the asset has finished loading.
        SE_FUNCTION(API())
        bool Save() override;

#endif

    public:
        // [MaterialBase]
        SE_FUNCTION(API())
        bool IsMaterialInstance() const override;

        // [IMaterial]
        const MaterialInfo& GetInfo() const override;

        SE_FUNCTION(API())
        GPUShader*      GetShader() const override;
        bool                IsReady() const override;
        DrawPass            GetDrawModes() const override;
        bool CanUseLightmap() const override;
        bool CanUseInstancing(InstancingHandler& handler) const override;
        void Bind(BindParameters& params) override;

        SE_FUNCTION(API())
        ShaderProgramInstance* GetProgram() override;

    private:
        void SyncShaderParameters(const List<MaterialParameterDeclaration>& declarations);

    protected:
        // [BinaryAsset]
        bool OnInit(AssetInitData& initData) override;

        // [ShaderAssetBase]
        BinaryAsset* GetShaderAsset() const override
        {
            return (BinaryAsset*)this;
        }

        // [MaterialBase]
        LoadResult load() override;
        void Unload(bool isReloading) override;
        AssetChunksFlag GetChunksToPreload() const override;

#if SE_EDITOR
        void OnDependencyModified(BinaryAsset* asset) override;
#endif
    };
} // SE
