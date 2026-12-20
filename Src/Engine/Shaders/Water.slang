#define USE_REFLECTION_LIGHTING

#include "Shaders/Lighting.slangh"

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
    if (DECODE_SHADING_MODEL(attributes.a) != SHADING_MODEL_WATER)
    {
        return 0;
    }

    // Only the nearest water layer wrote these two attachments. GBuffer0 still holds the bed.
    float4 normal = GBuffer1.Load(pixel);
    if (normal.a > 0.5)
    {
        return 0;
    }
    
    float3 n = DecodeNormal(normal.rgb);
    float3 surface = GetViewPos(lighting.GBuffer, input.TexCoord, Depth.Load(pixel).r);
    float3 position = mul(float4(surface, 1), lighting.GBuffer.InvViewMatrix).xyz;
    float3 v = normalize(lighting.GBuffer.ViewPos - position);
    if (lighting.IsOrthographic != 0)
    {
        v = -lighting.ViewDirection;
    }

    // WaterSurface already evaluated the interface BRDF and shoreline fade.
    float reflectionWeight = attributes.b * attributes.b;
    float3 incident = SampleReflectionRadiance(pixel.xy, n, v, attributes.r);
    return float4(incident * (reflectionWeight * (1.0 - attributes.g)), 0);
}
