#include "Shaders/GBuffer.slangh"
#include "Shaders/QuadCommon.slangh"

SHADER_PROGRAM(Trace, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_Trace))

struct SSRViewData
{
    GBufferData GBuffer;
    float4x4 ViewProjection;
    float3 ViewDirection;
    uint IsOrthographic;
    float2 HZBScale;
    float LastMip;
    uint Surface;
};

ConstantBuffer<SSRViewData> SSRView;
Texture2D<float4> SceneColor;
Texture2D<float> FurthestHZB;

#include "Shaders/SSRCommon.slangh"

float4 PS_Trace(Quad_VS2PS input) : SV_Target0
{
    int3 pixel = int3(int2(input.Position.xy), 0);
    float4 attributes = GBuffer2.Load(pixel);
    uint shadingModel = uint(round(attributes.a * 255.0));
    uint receiver = SHADING_MODEL_LIT;
    if (SSRView.Surface == 1)
        receiver = SHADING_MODEL_WATER;
    float roughness = attributes.r;
    if (shadingModel != receiver || roughness >= 0.8)
        return 0;

    float depth = Depth.Load(pixel).r;
    if (depth >= 1.0)
        return 0;

    float3 normal = DecodeNormal(GBuffer1.Load(pixel).rgb);
    float3 position = GetWorldPos(SSRView.GBuffer, input.TexCoord, depth);
    float3 view = normalize(SSRView.GBuffer.ViewPos - position);
    if (SSRView.IsOrthographic != 0)
        view = -SSRView.ViewDirection;
    if (dot(normal, view) <= 0)
        return 0;

    float3 direction = reflect(-view, normal);
    float2 hitUV;
    if (!TraceScreenRay(position + normal * 0.01, direction, roughness, hitUV))
        return 0;

    float2 size = SSRView.GBuffer.ScreenSize.xy;
    float2 edge = min(hitUV, 1.0 - hitUV) * size;
    float weight = smoothstep(0.0, 0.04 * min(size.x, size.y), min(edge.x, edge.y));
    weight *= 1.0 - smoothstep(0.4, 0.8, roughness);
    float3 radiance = SceneColor.SampleLevel(SamplerLinearClamp, hitUV, 0).rgb;
    return float4(radiance * weight, weight);
}
