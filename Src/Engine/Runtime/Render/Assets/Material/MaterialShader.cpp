#include <Runtime/Render/Assets/Material/MaterialShader.h>

#include <Runtime/Core/Serialization/MemoryReadStream.h>
#include <Runtime/Graphics/GPUContext.h>
#include <Runtime/Graphics/GPUDevice.h>
#include <Runtime/Graphics/Shaders/GPUShader.h>
#include <Runtime/Graphics/Shaders/GPUShaderProgram.h>
#include <Runtime/Graphics/Shaders/ShaderProgramInstance.h>
#include <Runtime/Render/Assets/Material/DeferredMaterialShader.h>
#include <Runtime/Render/Assets/Material/ForwardMaterialShader.h>
#include <Runtime/Render/Assets/Material/GUIMaterialShader.h>
#include <Runtime/Render/Assets/Material/MaterialParams.h>
#include <Runtime/Render/Assets/Material/WaterMaterialShader.h>
#include <Runtime/Render/RenderContext.h>
#include <Runtime/Render/RenderList.h>
#include <Runtime/Utilities/Time.h>

namespace SE
{
    namespace
    {
        class DummyMaterial final : public MaterialShader
        {
        public:
            DummyMaterial() : MaterialShader() {}
            void Bind(BindParameters&) override { m_SelectedProgram = nullptr; }
        };
    } // namespace

    IMaterial::BindParameters::BindParameters(GPUContext* pContext, const RenderContext& renderContext) :
        gpuContext(pContext), view(renderContext.view),
        renderBuffer(renderContext.buffers),
        firstDrawCall(nullptr), drawCallsCount(0)
    {}

    IMaterial::BindParameters::BindParameters(GPUContext*          pContext,
                                              const RenderContext& renderContext,
                                              const DrawCall&      drawCall) : BindParameters(pContext, renderContext)
    {
        firstDrawCall  = &drawCall;
        drawCallsCount = 1;
    }

    IMaterial::BindParameters::BindParameters(GPUContext*          pContext,
                                              const RenderContext& renderContext,
                                              const DrawCall*      pFirstDrawCall,
                                              int32 drawCallsCount) : BindParameters(pContext, renderContext)
    {
        firstDrawCall        = pFirstDrawCall;
        this->drawCallsCount = drawCallsCount;
    }

    MaterialShader::~MaterialShader()
    {
        Unload();
        DeleteObjectSafe(m_Shader);
    }

    MaterialShader* MaterialShader::Create(const StringView& name, MemoryReadStream& shaderCacheStream, const MaterialInfo& info)
    {
        MaterialShader* material = Create(info);
        if (material == nullptr)
        {
            return nullptr;
        }

        GPUShader* shader = GPUDevice::instance->CreateShader(name);

        if (!shader->Load(shaderCacheStream.GetPositionHandle(), shaderCacheStream.GetLength() - shaderCacheStream.GetPosition()))
        {
            Delete(material);
            DeleteObjectSafe(shader);
            LOG_ERROR("Render", "Shader load ShaderArtifact failed.");
            return nullptr;
        }

        String required;
        if (info.Domain == MaterialDomain::Water)
        {
            required = SE_TEXT("WaterSurface");
            if (!shader->HasProgram(SE_TEXT("WaterCoverage")) || !shader->HasProgram(SE_TEXT("Underwater")))
            {
                LOG_ERROR("Render", "Water material {0} requires WaterCoverage and Underwater. Reimport the material source.", name);
                Delete(material);
                DeleteObjectSafe(shader);
                return nullptr;
            }
        }
        else if (info.Domain == MaterialDomain::GUI)
        {
            required = SE_TEXT("GUI");
        }
        else if (info.BlendMode == MaterialBlendMode::Opaque)
        {
            required = SE_TEXT("GBuffer");
        }
        else
        {
            required = SE_TEXT("Forward");
        }

        if (!shader->HasProgram(required) ||
            (info.Domain == MaterialDomain::Surface &&
             (!shader->HasProgram(required + SE_TEXT("Instanced")) || !shader->HasProgram(SE_TEXT("Depth")) || !shader->HasProgram(SE_TEXT("DepthInstanced")))))
        {
            Delete(material);
            DeleteObjectSafe(shader);
            LOG_ERROR("Render", "ShaderArtifact material is missing required Programs.");
            return nullptr;
        }

        material->m_IsLoaded = true;
        material->m_Shader   = shader;
        material->m_Info     = info;

        return material;
    }

    MaterialShader* MaterialShader::Create(const MaterialInfo& info)
    {
        MaterialShader* material = nullptr;
        switch (info.Domain)
        {
            case MaterialDomain::Surface:
                material = info.BlendMode == MaterialBlendMode::Opaque ? static_cast<MaterialShader*>(New<DeferredMaterialShader>()) : static_cast<MaterialShader*>(New<ForwardMaterialShader>());
                break;
            case MaterialDomain::GUI:
                material = New<GUIMaterialShader>();
                break;
            case MaterialDomain::Water:
                material = New<WaterMaterialShader>();
                break;
            default:
                LOG_ERROR("Render", "Unsupported ShaderArtifact material domain {0}.", static_cast<int32>(info.Domain));
                return nullptr;
        }
        material->m_Info = info;
        return material;
    }

    MaterialShader* MaterialShader::CreateDummy(MemoryReadStream& shaderCacheStream, const MaterialInfo& info)
    {
        auto material        = New<DummyMaterial>();
        material->m_Info     = info;
        material->m_IsLoaded = true;
        return material;
    }

    void MaterialShader::Unload()
    {
        m_IsLoaded        = false;
        m_SelectedProgram = nullptr;

        for (ProgramState& state : m_Programs)
        {
            DeleteObjectSafe(state.Instance);
            DeleteObjectSafe(state.Pipeline);
        }
        m_Programs.Clear();

        if (m_Shader)
        {
            m_Shader->ReleaseGPU();
        }
    }

    const MaterialInfo& MaterialShader::GetInfo() const { return m_Info; }
    GPUShader* MaterialShader::GetShader() const { return m_Shader; }
    bool MaterialShader::IsReady() const { return m_IsLoaded; }

    bool MaterialShader::HasProgram(const String& programName) const
    {
        return m_Shader && m_Shader->HasProgram(programName);
    }

    ShaderProgramInstance* MaterialShader::GetProgram() { return m_SelectedProgram; }

    GPUPipelineState::Description MaterialShader::GetSurfacePipelineDescription(const BindParameters& params) const
    {
        auto        description      = GPUPipelineState::Description::Default;
        const auto& view             = params.view;
        description.DepthWriteEnable = EnumHasNoneFlags(m_Info.FeaturesFlags, MaterialFeatures::DisableDepthWrite);
        if (EnumHasAnyFlags(m_Info.FeaturesFlags, MaterialFeatures::DisableDepthTest))
        {
            description.DepthFunc   = ComparisonFunc::Always;
            description.DepthEnable = description.DepthWriteEnable;
        }
        if (view.Pass == DrawPass::Depth)
        {
            description.DepthClipEnable  = false;
            description.DepthWriteEnable = true;
            description.DepthEnable      = true;
            description.DepthFunc        = ComparisonFunc::Less;
        }
        else if (view.Pass == DrawPass::MotionVectors)
        {
            description.DepthWriteEnable = false;
            description.DepthEnable      = true;
            description.DepthFunc        = ComparisonFunc::LessEqual;
        }
        description.Wireframe = EnumHasAnyFlags(m_Info.FeaturesFlags, MaterialFeatures::Wireframe) || view.Mode == ViewMode::Wireframe;
        description.CullMode = view.Pass == DrawPass::Depth ? CullMode::TwoSided : m_Info.CullMode;
        if (description.CullMode != CullMode::TwoSided && params.firstDrawCall &&
            params.firstDrawCall->WorldDeterminantSign < 0)
        {
            description.CullMode = description.CullMode == CullMode::Normal ? CullMode::Inverted : CullMode::Normal;
        }
        return description;
    }

    bool MaterialShader::BindProgram(BindParameters&                          params,
                                     const String&                            programName,
                                     const GPUPipelineState::Description& description)
    {
        m_SelectedProgram = nullptr;
        if (!m_IsLoaded || !m_Shader || !params.materialVariants)
        {
            return false;
        }

        // Compare the two ranges in submission order without building a combined list on cache hits.
        const ShaderVariants& materialVariants = *params.materialVariants;
        const int32           renderCount      = params.variants.Count();
        const int32           variantCount     = renderCount + materialVariants.Count();
        ProgramState*         selected         = nullptr;
        for (ProgramState& state : m_Programs)
        {
            if (state.Name != programName || state.Instanced != params.UseInstancing ||
                state.Description.CullMode != description.CullMode || state.Description.Wireframe != description.Wireframe ||
                state.Variants.Count() != variantCount)
            {
                continue;
            }
            int32 index = 0;
            while (index < variantCount)
            {
                const ShaderVariant* requested;
                if (index < renderCount)
                {
                    requested = &params.variants[index];
                }
                else
                {
                    requested = &materialVariants[index - renderCount];
                }
                const ShaderVariant& cached = state.Variants[index];
                if (cached.name != requested->name || cached.value != requested->value)
                {
                    break;
                }
                index++;
            }
            if (index == variantCount)
            {
                selected = &state;
                break;
            }
        }

        if (!selected)
        {
            ProgramState state;
            state.Variants = params.variants;
            state.Variants.Push(materialVariants);
            if (params.UseInstancing)
            {
                // Instancing is already part of the cache key. Only the GPU request needs the macro.
                state.Variants.Push(SE_TEXT("INSTANCING"), SE_TEXT("USE_INSTANCING"));
                const bool created = m_Shader->GetOrCreateProgram(programName + SE_TEXT("Instanced"), state.Variants, state.Program);
                state.Variants.Pop();
                if (!created)
                {
                    return false;
                }
            }
            else if (!m_Shader->GetOrCreateProgram(programName, state.Variants, state.Program))
            {
                return false;
            }

            state.Name        = programName;
            state.Instanced   = params.UseInstancing;
            state.Description = description;
            state.Instance = New<ShaderProgramInstance>();

            state.Pipeline = GPUDevice::instance->CreatePipelineState();

            if (!state.Pipeline->Init(description, state.Program))
            {
                DeleteObjectSafe(state.Instance);
                DeleteObjectSafe(state.Pipeline);
                return false;
            }

            m_Programs.Add(MoveTemp(state));
            selected = &m_Programs.Last();
        }

        // Reset every draw, so a cleared override or missing resource never inherits a previous draw's value.
        if (!selected->Instance->Initialize(selected->Program))
        {
            return false;
        }

        MaterialParameter::BindMeta meta;
        meta.Program = selected->Instance;
        meta.Buffers = m_Info.Domain == MaterialDomain::GUI ? nullptr : params.renderBuffer;
        meta.CanSampleDepth = m_Info.BlendMode != MaterialBlendMode::Opaque && GPUDevice::instance->GetGPULimits().HasReadOnlyDepth;
        meta.CanSampleGBuffer = m_Info.BlendMode != MaterialBlendMode::Opaque;

        if (!MaterialParams::Bind(params.paramsLink, meta))
        {
            return false;
        }

        params.gpuContext->SetState(selected->Pipeline);
        m_SelectedProgram = selected->Instance;
        return true;
    }
} // namespace SE
