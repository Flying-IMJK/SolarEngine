#include "Shaders/Common.slangh"
#include "Shaders/QuadCommon.slangh"
#include "Shaders/GBuffer.slangh"
#include "Shaders/ReflectionCommon.slangh"

SHADER_PROGRAM(PrepareWater, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_PrepareWater))
SHADER_PROGRAM(WaterComposite, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_WaterComposite))

Texture2D<float4> SceneColor;
Texture2D<float> SceneDepth;

struct WaterBackground
{
    float4 Color : SV_Target0;
    float Depth : SV_Target1;
};

WaterBackground PS_PrepareWater(Quad_VS2PS input)
{
    int3 pixel = int3(int2(input.Position.xy), 0);
    WaterBackground output;
    output.Color = SceneColor.Load(pixel);
    output.Depth = SceneDepth.Load(pixel);
    return output;
}

float4 PS_WaterComposite(Quad_VS2PS input) : SV_Target0
{
    int3 pixel = int3(int2(input.Position.xy), 0);
    float4 attributes = GBuffer2.Load(pixel);
    if (uint(round(attributes.a * 255.0)) != SHADING_MODEL_WATER)
        return 0;

    // Only the nearest water layer wrote these two attachments. GBuffer0 still holds the bed.
    float3 n = DecodeNormal(GBuffer1.Load(pixel).rgb);
    float3 surface = GetViewPos(lighting.GBuffer, input.TexCoord, Depth.Load(pixel).r);
    float3 position = mul(float4(surface, 1), lighting.GBuffer.InvViewMatrix).xyz;
    float3 v = normalize(lighting.GBuffer.ViewPos - position);
    if (lighting.IsOrthographic != 0)
        v = -lighting.ViewDirection;

    float bedDepth = GetViewPos(lighting.GBuffer, input.TexCoord, SceneDepth.Load(pixel)).z;
    float shore = smoothstep(0.0, 0.5, bedDepth - surface.z);
    float3 specular = EvaluateReflection(pixel.xy, n, v, WaterF0, attributes.r);
    float foam = attributes.g;
    return float4(specular * (shore * (1.0 - foam)), 0);
}
