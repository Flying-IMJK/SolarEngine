#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/Assets/Texture/CubeTexture.h>
#include <Runtime/Render/RenderDrawCall.h>
#include <Runtime/Resource/AssetRef.h>
#include <Runtime/Resource/Assets/Materials/Shader.h>

namespace SE
{
    class GPUPipelineState;
    class ShaderProgramInstance;

    SE_ENUM(Reflect, API())
    enum class SkyType
    {
        SkyBox = 0,
        Physical
    };

    /// <summary>
    /// Sky actor renders atmosphere around the scene with fog and sky.
    /// </summary>
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Atmosphere/Sky\")"))
    class SE_API_RUNTIME Sky : public RenderActor, public ISkyRenderer, public ISkyAtmosphereRenderer/*, public IAtmosphericFogRenderer,*/
    {
        SCRIPTING_TYPE(Sky);
        SE_DEFINE_CLASS(Sky, RenderActor);
    private:
        AssetRef<Shader> m_Shader = nullptr;
        GPUPipelineState*  m_PsoSkyBox = nullptr;
        ShaderProgramInstance* m_SkyBoxProgram = nullptr;
        int32 m_SceneRenderingKey = -1;

    public:
        ~Sky() override;

        /// <summary>
        /// The cube texture to draw.
        /// </summary> 
        SE_FIELD(API(Attributes = "EditorOrder(20), DefaultValue(null), EditorDisplay(\"Skybox\")"))
        AssetRef<CubeTexture> CubeTexture = nullptr;

        /// <summary>
        /// The skybox texture tint color.
        /// </summary>
        SE_FIELD(API(Attributes="EditorOrder(40), DefaultValue(typeof(Color), \"1,1,1,1\"), EditorDisplay(\"Skybox\")"))
        Color Color = Colors::White;

        /// <summary>
        /// The skybox texture exposure value. Can be used to make skybox brighter or dimmer.
        /// </summary>
        SE_FIELD(API(Attributes="EditorOrder(50), DefaultValue(0.0f), Limit(-100, 100, 0.01f), EditorDisplay(\"Skybox\")"))
        float Exposure = 0.0f;

        SE_FIELD(API(Attributes = "EditorOrder(30), EditorDisplay(\"Atmosphere\", EditorDisplayAttribute.InlineStyle)"))
        SkyAtmosphereData AtmosphereData;
    public:
        SE_FIELD(API(Attributes = "EditorOrder(10), DefaultValue(null), EditorDisplay(\"Sky\")"))
        SkyType RenderSkyType = SkyType::Physical;

        /// <summary>
        /// The sun disc scale.
        /// </summary>
        SE_FIELD(API(Attributes="EditorOrder(20), DefaultValue(2.0f), EditorDisplay(\"Sky\"), Limit(0, 100, 0.01f)"))
        float SunDiscScale = 2.0f;

        /// <summary>
        /// The sun power.
        /// </summary>
        SE_FIELD(API(Attributes="EditorOrder(30), DefaultValue(8.0f), EditorDisplay(\"Sky\"), Limit(0, 1000, 0.01f)"))
        float SunPower = 8.0f;

    private:
        void ReleasePrograms();
        void OnShaderReloading(Asset* pAsset) { ReleasePrograms(); }
        bool SetupProgram(bool capture = false);
        GPUPipelineState* m_CapturePipeline = nullptr;
        ShaderProgramInstance* m_CaptureProgram = nullptr;
        uint64 m_CubeRevision = 0;
        void OnCubeLoaded() { ++m_CubeRevision; }
        // void InitConfig(AtmosphericFogData& config) const;

    public:
        // [Actor]
#if SE_EDITOR
        /*BoundingBox GetEditorBox() const override
        {
            const Float3 size(50);
            return BoundingBox(_transform.Translation - size, _transform.Translation + size);
        }*/
#endif

        void RenderDraw(RenderContext& renderContext) override;
        void RenderDraw(RenderContextBatch& batch) override;
        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;

        /// <summary>
        /// Queries sky resource loading without waiting. Texture mip residency must be checked separately.
        /// </summary>
        SE_FUNCTION(API())
        bool HasContentLoaded() const;
        // bool IntersectsItself(const Ray& ray, float& distance, Float3& normal) override;

        // [IAtmosphericFogRenderer]
        // void DrawFog(GPUContext* context, RenderContext& renderContext, GPUTextureView* output) override;

        // [ISkyRenderer]
        bool IsDynamicSky() const override;
        bool CaptureFace(RenderContext& context, int32 face) override;
        ShaderProgramInstance* ApplySky(GPUContext* context, RenderContext& renderContext, const Matrix& world) override;

        // [ISkyAtmosphereRenderer]
        void ApplySkyAtmosphere(SkyAtmosphereData& data) override;

    protected:
        // [Actor]
        void EndPlay() override;
        void OnEnable() override;
        void OnDisable() override;
        void OnTransformChanged() override;
    };
} // SE
