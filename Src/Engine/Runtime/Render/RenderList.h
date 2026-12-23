#pragma once
#include "PostProcessSettings.h"
#include "RenderDrawCall.h"
#include "RenderEnum.h"
#include "Assets/Geometry/StaticMeshVertexFactory.h"
#include "Utils/RendererAllocation.hpp"
#include "Utils/RenderListBuffer.hpp"

#include "Runtime/Core/Types/Object.h"
#include "Runtime/Core/Memory/Memory.h"
#include "Runtime/Graphics/DynamicBuffer.h"

#include "Assets/Material/IMaterial.h"

#include <Runtime/Core/Types/Collections/Dictionary.h>
#include <Runtime/Render/Assets/Texture/CubeTexture.h>
#include <Runtime/Resource/AssetRef.h>

namespace SE
{
    class WaterSimulation;
    struct WaterDrawData
    {
        WaterSimulation* Provider;
        uint32           Bands;
        bool             IsOcean;
        float            OceanCellSize = 0.0f;
        Float4           OceanGrid = Float4::Zero;
    };

    class PostFxVolume;
    class SceneRendering;
    struct RenderContextBatch;
    struct BoundingSphere;
    struct DrawCall;
    struct RenderContext;
    class MaterialDrawProgram;

    /// <summary>
    /// Structure that contains information about light for shaders.
    /// </summary>
    GES_PACK_STRUCT(struct SE_API_RUNTIME LightData {
        Float2 SpotAngles;
        float SourceRadius;
        float SourceLength;
        Float3 Color;
        float MinRoughness;
        Float3 Position;
        float CastShadows;
        Float3 Direction;
        float Radius;
        float RadiusInv;
        float  Padding0;
        float  Padding1;
        float  Padding2;
    });

    /// <summary>
    /// Structure that contains information about light for shaders.
    /// </summary>
    GES_PACK_STRUCT(struct SE_API_RUNTIME LightShadowData {
        Float2 ShadowMapSize;
        float Sharpness;
        float Fade;
        float NormalOffsetScale;
        float Bias;
        float FadeDistance;
        uint32 NumCascades;
        Float4 CascadeSplits;
        Matrix ShadowVP[6];
        });

    struct RendererDirectionalLightData
    {
        Float3 Position;
        float MinRoughness;

        Float3 Illuminance;
        float ShadowsStrength;

        Float3 Direction;
        float ShadowsFadeDistance;

        float ShadowsNormalOffsetScale;
        float ShadowsDepthBias;
        float ShadowsSharpness;
        float VolumetricScatteringIntensity;

        StaticMask StaticFlags;
        float IndirectLightingIntensity;
        int16 ShadowDataIndex = -1;
        uint8 CastVolumetricShadow : 1;
        uint8 RenderedVolumetricFog : 1;

        float ShadowsDistance;
        int32 CascadeCount;
        float Cascade1Spacing;
        float Cascade2Spacing;
        float Cascade3Spacing;
        float Cascade4Spacing;

        PartitionMode PartitionMode;
        float ContactShadowsLength;
        ShadowsCastingMode ShadowsMode;

        UID ID;

        void SetupLightData(LightData* data, bool useShadow) const;
    };

    struct RendererSpotLightData
    {
        Float3 Position;
        float MinRoughness;

        Float3 Color;
        float ShadowsStrength;

        Float3 Direction;
        float ShadowsFadeDistance;

        float ShadowsNormalOffsetScale;
        float ShadowsDepthBias;
        float ShadowsSharpness;
        float VolumetricScatteringIntensity;

        float ShadowsDistance;
        float Radius;
        float SourceRadius;

        Float3 UpVector;
        float OuterConeAngle;

        float CosOuterCone;
        float InvCosConeDifference;
        float ContactShadowsLength;
        float IndirectLightingIntensity;
        ShadowsCastingMode ShadowsMode;

        StaticMask StaticFlags;
        int16 ShadowDataIndex = -1;
        uint8 CastVolumetricShadow : 1;
        uint8 RenderedVolumetricFog : 1;

        GPUTexture* IESTexture;
        UID ID;

        void SetupLightData(LightData* data, bool useShadow) const;
    };

    struct RendererPointLightData
    {
        Float3 Position;
        float MinRoughness;

        Float3 Color;
        float ShadowsStrength;

        Float3 Direction;
        float ShadowsFadeDistance;

        float ShadowsNormalOffsetScale;
        float ShadowsDepthBias;
        float ShadowsSharpness;
        float VolumetricScatteringIntensity;

        float ShadowsDistance;
        float Radius;
        float SourceRadius;

        float SourceLength;
        float ContactShadowsLength;
        float IndirectLightingIntensity;
        ShadowsCastingMode ShadowsMode;

        StaticMask StaticFlags;
        int16 ShadowDataIndex = -1;
        uint8 CastVolumetricShadow : 1;
        uint8 RenderedVolumetricFog : 1;

        GPUTexture* IESTexture;
        UID ID;

        void SetupLightData(LightData* data, bool useShadow) const;
    };

    struct RendererSkyLightData
    {
        UID ID;
        uint64 EnableOrder;
        Float3 Position;
        Float3 Color;
        bool Realtime;
        bool LowerHemisphereIsSolidColor;
        Float3 LowerHemisphereColor;
        AssetRef<CubeTexture> Image;
        uint64 ImageRevision;
    };


    /// <summary>
    /// The draw calls list types.
    /// </summary>
    enum class DrawCallsListType
    {
        /// <summary>
        /// Hardware depth rendering.
        /// </summary>
        Depth,

        /// <summary>
        /// GBuffer rendering.
        /// </summary>
        GBuffer,

        /// <summary>
        /// GBuffer rendering after decals.
        /// </summary>
        GBufferNoDecals,

        /// <summary>
        /// Transparency rendering.
        /// </summary>
        Forward,

        /// <summary>
        /// Distortion accumulation rendering.
        /// </summary>
        Distortion,

        /// <summary>
        /// Motion vectors rendering.
        /// </summary>
        MotionVectors,

        /// Water surfaces using the shared scene draw calls.
        Water,

        MAX,
    };


    /// <summary>
    /// Represents a patch of draw calls that can be submitted to rendering.
    /// </summary>
    struct DrawBatch
    {
        /// <summary>
        /// Draw calls sorting key (shared by the all draw calls withing a patch).
        /// </summary>
        uint64 SortKey;

        /// <summary>
        /// The first draw call index.
        /// </summary>
        uint16 StartIndex;

        /// <summary>
        /// A number of draw calls to be submitted at once.
        /// </summary>
        uint16 BatchSize;

        /// <summary>
        /// The total amount of instances (sum from all draw calls in this batch).
        /// </summary>
        uint32 InstanceCount;

        bool operator<(const DrawBatch& other) const
        {
            return SortKey < other.SortKey;
        }
    };

    struct BatchedDrawCall
    {
        DrawCall DrawCall;
        List<StaticMeshInstanceData, RendererAllocation> Instances;
    };


    /// <summary>
    /// Represents a list of draw calls.
    /// </summary>
    struct DrawCallsList
    {
        /// <summary>
        /// The list of draw calls indices to render.
        /// </summary>
        RenderListBuffer<int32> Indices;

        /// <summary>
        /// The list of external draw calls indices to render.
        /// </summary>
        RenderListBuffer<int32> PreBatchedDrawCalls;

        /// <summary>
        /// The draw calls batches (for instancing).
        /// </summary>
        List<DrawBatch> Batches;

        /// <summary>
        /// True if draw calls batches list can be rendered using hardware instancing, otherwise false.
        /// </summary>
        bool CanUseInstancing;

        void Clear();
        bool IsEmpty() const;
    };


    /// <summary>
    /// Rendering cache container object for the draw calls collecting, sorting and executing.
    /// </summary>
    SE_CLASS(API(Sealed))
    class SE_API_RUNTIME RenderList : public ScriptingObject
    {
        SCRIPTING_TYPE(RenderList);
    public:
        /// <summary>
        /// Allocates the new renderer list object or reuses already allocated one.
        /// </summary>
        /// <returns>The cache object.</returns>
        static RenderList* GetFromPool();

        /// <summary>
        /// Frees the list back to the pool.
        /// </summary>
        /// <param name="cache">The cache.</param>
        static void ReturnToPool(RenderList* cache);

        /// <summary>
        /// Cleanups the static data cache used to accelerate draw calls sorting. Use it to reduce memory pressure.
        /// </summary>
        static void CleanupCache();

    public:
        /// <summary>
        /// All scenes for rendering.
        /// </summary>
        List<SceneRendering*> Scenes;

#if SE_EDITOR
        // Selection belongs to this view only. -1 selects the actor itself.
        Dictionary<UID, int32> GizmoSelection;
#endif

        /// <summary>
        /// Draw calls list (for all draw passes).
        /// </summary>
        RenderListBuffer<DrawCall> DrawCalls;
        // Water actors submit synchronously, each with its own virtual material.
        Dictionary<IMaterial*, WaterDrawData> WaterDraws;

        /// <summary>
        /// Draw calls list with pre-batched instances (for all draw passes).
        /// </summary>
        RenderListBuffer<BatchedDrawCall> BatchedDrawCalls;

        /// <summary>
        /// The draw calls lists. Each for the separate draw pass.
        /// </summary>
        DrawCallsList DrawCallsLists[(int32)DrawCallsListType::MAX];

        /// <summary>
        /// The additional draw calls list for Depth drawing into Shadow Projections that use DrawCalls from main render context. This assumes that RenderContextBatch contains main context and shadow projections only.
        /// </summary>
        DrawCallsList ShadowDepthDrawCallsList;

        /// <summary>
        /// Light pass members - directional lights
        /// </summary>
        RenderListBuffer<RendererDirectionalLightData> DirectionalLights;

        /// <summary>
        /// Light pass members - point lights
        /// </summary>
        RenderListBuffer<RendererPointLightData> PointLights;

        /// <summary>
        /// Light pass members - spot lights
        /// </summary>
        RenderListBuffer<RendererSpotLightData> SpotLights;

        /// <summary>
        /// Light pass members - sky lights
        /// </summary>
        RenderListBuffer<RendererSkyLightData> SkyLights;

        /// <summary>
        /// Environment probes to use for rendering reflections
        /// </summary>
        // List<EnvironmentProbe*> EnvironmentProbes;

        /// <summary>
        /// Decals registered for the rendering.
        /// </summary>
        // List<Decal*> Decals;

        /// <summary>
        /// Local volumetric fog particles registered for the rendering.
        /// </summary>
        RenderListBuffer<DrawCall> VolumetricFogParticles;

        /// <summary>
        /// Sky/skybox renderer proxy to use (only one per frame)
        /// </summary>
        ISkyRenderer* Sky;
        UID SkyID = UID::Empty;
        UID SkyImageID = UID::Empty;
        uint64 SkyImageRevision = 0;
        int32 SkyResidentMips = 0;

        /// <summary>
        /// SkyAtmosphere renderer proxy to use (only one per frame)
        /// </summary>
        ISkyAtmosphereRenderer* SkyAtmosphere;

        /// <summary>
        /// Atmospheric fog renderer proxy to use (only one per frame)
        /// </summary>
        IAtmosphericFogRenderer* AtmosphericFog;

        /// <summary>
        /// Post effects to render.
        /// </summary>
        // List<PostProcessEffect*> PostFx;

        /// <summary>
        /// The renderer setup for the frame drawing.
        /// </summary>
        // RenderSetup Setup;

        /// <summary>
        /// The post process settings.
        /// </summary>
        SE_FIELD(API())
        PostProcessSettings PostSettings;

        // Borrows the volume until BlendSettings consumes this view's candidates before PreRender.
        void AddSettingsBlend(const PostFxVolume* pVolume, float weight, float sizeSquared);

        /// <summary>
        /// Camera frustum corners in World Space
        /// </summary>
        Float3 FrustumCornersWs[8];

        /// <summary>
        /// Camera frustum corners in View Space
        /// </summary>
        Float3 FrustumCornersVs[8];

    public:

        /// <summary>
        /// Blends the postprocessing settings into the final options.
        /// </summary>
        void BlendSettings();

        /// <summary>
        /// Runs the post fx materials pass. Uses input/output buffer to render all materials. Uses temporary render target as a ping pong buffer if required (the same format and description).
        /// </summary>
        /// <param name="context">The context.</param>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="locationA">The material postFx location.</param>
        /// <param name="locationB">The custom postFx location.</param>
        /// <param name="inputOutput">The input and output texture.</param>
        // void RunPostFxPass(GPUContext* context, RenderContext& renderContext, MaterialPostFxLocation locationA, PostProcessEffectLocation locationB, GPUTexture*& inputOutput);

        /// <summary>
        /// Runs the material post fx pass. Uses input and output buffers as a ping pong to render all materials.
        /// </summary>
        /// <param name="context">The context.</param>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="location">The material postFx location.</param>
        /// <param name="input">The input texture.</param>
        /// <param name="output">The output texture.</param>
        // void RunMaterialPostFxPass(GPUContext* context, RenderContext& renderContext, MaterialPostFxLocation location, GPUTexture*& input, GPUTexture*& output);

        /// <summary>
        /// Runs the custom post fx pass. Uses input and output buffers as a ping pong to render all effects.
        /// </summary>
        /// <param name="context">The context.</param>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="location">The custom postFx location.</param>
        /// <param name="input">The input texture.</param>
        /// <param name="output">The output texture.</param>
        // void RunCustomPostFxPass(GPUContext* context, RenderContext& renderContext, PostProcessEffectLocation location, GPUTexture*& input, GPUTexture*& output);

        /// <summary>
        /// Determines whether any Custom PostFx specified by given type. Used to pick a faster rendering path by the frame rendering module.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="postProcess">The PostFx location to check (for scripts).</param>
        /// <returns>True if render any postFx of the given type, otherwise false.</returns>
        // bool HasAnyPostFx(const RenderContext& renderContext, PostProcessEffectLocation postProcess) const;

        /// <summary>
        /// Determines whether any Material PostFx specified by given type. Used to pick a faster rendering path by the frame rendering module.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="materialPostFx">The PostFx location to check (for materials).</param>
        /// <returns>True if render any postFx of the given type, otherwise false.</returns>
        // bool HasAnyPostFx(const RenderContext& renderContext, MaterialPostFxLocation materialPostFx) const;

        /// <summary>
        /// Determines whether any Custom PostFx or Material PostFx specified by given type. Used to pick a faster rendering path by the frame rendering module.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="postProcess">The PostFx location to check (for scripts).</param>
        /// <param name="materialPostFx">The PostFx location to check (for materials).</param>
        /// <returns>True if render any postFx of the given type, otherwise false.</returns>
        // bool HasAnyPostFx(const RenderContext& renderContext, PostProcessEffectLocation postProcess, MaterialPostFxLocation materialPostFx) const
        // {
        //     return HasAnyPostFx(renderContext, postProcess) || HasAnyPostFx(renderContext, materialPostFx);
        // }

    public:
        /// <summary>
        /// Init cache for given task
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        void Init(RenderContext& renderContext);

        /// <summary>
        /// Clear cached data
        /// </summary>
        void Clear();

    public:
        /// <summary>
        /// Adds the draw call to the draw lists.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="drawModes">The object draw modes.</param>
        /// <param name="staticFlags">The object static flags.</param>
        /// <param name="drawCall">The draw call data.</param>
        /// <param name="receivesDecals">True if the rendered mesh can receive decals.</param>
        /// <param name="sortOrder">Object sorting key.</param>
        // Copies geometry and selection for this frame; parameters remain current Draw inputs.
        void AddDrawCall(const RenderContext& renderContext, DrawPass drawModes, StaticMask staticFlags, DrawCall& drawCall, bool receivesDecals = true, int16 sortOrder = 0);

        /// <summary>
        /// Adds the draw call to the draw lists and references it in other render contexts. Performs additional per-context frustum culling.
        /// </summary>
        /// <param name="renderContextBatch">The rendering context batch. This assumes that RenderContextBatch contains main context and shadow projections only.</param>
        /// <param name="drawModes">The object draw modes.</param>
        /// <param name="staticFlags">The object static flags.</param>
        /// <param name="shadowsMode">The object shadows casting mode.</param>
        /// <param name="bounds">The object bounds.</param>
        /// <param name="drawCall">The draw call data.</param>
        /// <param name="receivesDecals">True if the rendered mesh can receive decals.</param>
        /// <param name="sortOrder">Object sorting key.</param>
        void AddDrawCall(const RenderContextBatch& renderContextBatch, DrawPass drawModes, StaticMask staticFlags, ShadowsCastingMode shadowsMode,
            const BoundingSphere& bounds, DrawCall& drawCall, bool receivesDecals = true, int16 sortOrder = 0);

        /// <summary>
        /// Sorts the collected draw calls list.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="reverseDistance">If set to <c>true</c> reverse draw call distance to the view. Results in back to front sorting.</param>
        /// <param name="listType">The collected draw calls list type.</param>
        FORCE_INLINE void SortDrawCalls(const RenderContext& renderContext, bool reverseDistance, DrawCallsListType listType)
        {
            const bool stable = listType == DrawCallsListType::Forward;
            SortDrawCalls(renderContext, reverseDistance, DrawCallsLists[(int32)listType], DrawCalls, stable);
        }

        /// <summary>
        /// Sorts the collected draw calls list.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="reverseDistance">If set to <c>true</c> reverse draw call distance to the view. Results in back to front sorting.</param>
        /// <param name="list">The collected draw calls indices list.</param>
        /// <param name="drawCalls">The collected draw calls list.</param>
        /// <param name="stable">If set to <c>true</c> draw batches will be additionally sorted to prevent any flickering, otherwise Depth Buffer will smooth out any non-stability in sorting.</param>
        void SortDrawCalls(const RenderContext& renderContext, bool reverseDistance, DrawCallsList& list, const RenderListBuffer<DrawCall>& drawCalls, bool stable = false);

        /// <summary>
        /// Executes the collected draw calls.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="listType">The collected draw calls list type.</param>
        /// <param name="input">The input scene color. It's optional and used in forward/postFx rendering.</param>
        FORCE_INLINE void ExecuteDrawCalls(const RenderContext& renderContext, DrawCallsListType listType, Function<void(IMaterial*)> prepareDraw = {}, GPUTextureView* input = nullptr)
        {
            ExecuteDrawCalls(renderContext, DrawCallsLists[(int32)listType], DrawCalls, prepareDraw, input);
        }

        /// <summary>
        /// Executes the collected draw calls.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="list">The collected draw calls indices list.</param>
        /// <param name="input">The input scene color. It's optional and used in forward/postFx rendering.</param>
        FORCE_INLINE void ExecuteDrawCalls(const RenderContext& renderContext, DrawCallsList& list, Function<void(IMaterial*)> prepareDraw = {}, GPUTextureView* input = nullptr)
        {
            ExecuteDrawCalls(renderContext, list, DrawCalls, prepareDraw, input);
        }

        /// <summary>
        /// Executes the collected draw calls.
        /// </summary>
        /// <param name="renderContext">The rendering context.</param>
        /// <param name="list">The collected draw calls indices list.</param>
        /// <param name="drawCalls">The collected draw calls list.</param>
        /// <param name="input">The input scene color. It's optional and used in forward/postFx rendering.</param>
        void ExecuteDrawCalls(const RenderContext& renderContext, DrawCallsList& list, const RenderListBuffer<DrawCall>& drawCalls, Function<void(IMaterial*)> prepareDraw, GPUTextureView* input);

        /// Submit an ordered subset of draw calls without batching.
        void ExecuteDrawCalls(const RenderContext& renderContext, IMaterial::BindParameters& params, Span<int32> indices, const RenderListBuffer<DrawCall>& drawCalls, Function<void(IMaterial*)>& prepareDraw);


    private:
        struct VolumeBlend
        {
            const PostFxVolume* Volume;
            float Weight;
            int32 Priority;
            float SizeSquared;
        };

        List<VolumeBlend> m_VolumeBlends;
        DynamicVertexBuffer m_InstanceBuffer;

        struct DrawSubmitContext
        {
            const RenderContext*       renderContext;
            const DrawCall*            draw;
            uint32                     instanceCount;
            GPUBuffer*                 pInstances;
            uint32                     offset;
            IMaterial::BindParameters* bindParameters;
            Function<void(IMaterial*)>* PrepareDraw;
        };

        void DrawSubmit(DrawSubmitContext& submitContext);
    };


    struct SurfaceDrawCallHandler
    {
        static void GetHash(const DrawCall& drawCall, uint32& batchKey);
        static bool CanBatch(const DrawCall& a, const DrawCall& b);
        static void WriteDrawCall(StaticMeshInstanceData* instanceData, const DrawCall& drawCall);
    };

}// SE
