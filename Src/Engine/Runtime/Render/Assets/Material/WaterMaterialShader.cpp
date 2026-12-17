#include <Runtime/Render/Assets/Material/WaterMaterialShader.h>

#include <Runtime/Render/RenderContext.h>

namespace SE
{
    DrawPass WaterMaterialShader::GetDrawModes() const
    {
        return DrawPass::Water;
    }

    void WaterMaterialShader::Bind(BindParameters& params)
    {
        m_SelectedProgram = nullptr;
        if (params.renderContext.view.Pass != DrawPass::Water || params.UseInstancing)
        {
            return;
        }

        auto description = GetSurfacePipelineDescription(params);
        // The shader composites against the scene color and writes the nearest water surface.
        description.BlendMode        = BlendingMode::Opaque;
        description.DepthEnable      = true;
        description.DepthWriteEnable = true;
        description.DepthFunc        = ComparisonFunc::LessEqual;
        BindProgram(params, SE_TEXT("WaterSurface"), description);
    }
} // namespace SE
