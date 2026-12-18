#include <Runtime/Render/Assets/Material/WaterMaterialShader.h>

#include <Runtime/Render/RenderContext.h>

namespace SE
{
    DrawPass WaterMaterialShader::GetDrawModes() const
    {
        return DrawPass::WaterSurface;
    }

    void WaterMaterialShader::Bind(BindParameters& params)
    {
        m_SelectedProgram = nullptr;
        if (params.UseInstancing)
        {
            return;
        }

        const DrawPass pass = params.renderContext.view.Pass;
        if (pass == DrawPass::Underwater)
        {
            auto description = GPUPipelineState::Description::DefaultFullscreenTriangle;
            description.BlendMode                       = BlendingMode::AlphaBlend;
            description.BlendMode.RenderTargetWriteMask = BlendingMode::ColorWrite::RGB;
            BindProgram(params, SE_TEXT("Underwater"), description);
            return;
        }

        auto description = GetSurfacePipelineDescription(params);
        // The shader composites against the scene color and writes the nearest water surface.
        description.BlendMode        = BlendingMode::Opaque;
        description.DepthEnable      = true;
        description.DepthWriteEnable = true;
        description.DepthFunc        = ComparisonFunc::LessEqual;
        if (pass == DrawPass::WaterSurface || pass == (DrawPass::WaterSurface | DrawPass::WaterCoverage))
        {
            if (EnumHasAllFlags(pass, DrawPass::WaterCoverage))
            {
                description.CullMode = CullMode::TwoSided;
            }
            BindProgram(params, SE_TEXT("WaterSurface"), description);
            return;
        }
        if (pass == DrawPass::WaterCoverage)
        {
            description.CullMode  = CullMode::TwoSided;
            description.Wireframe = false;
            BindProgram(params, SE_TEXT("WaterCoverage"), description);
        }
    }
} // namespace SE
