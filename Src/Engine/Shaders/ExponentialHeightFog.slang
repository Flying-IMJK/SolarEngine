#define USE_HEIGHT_FOG

#include "Shaders/Common.slangh"
#include "Shaders/Atmosphere.slangh"

SHADER_PROGRAM(HeightFog, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_HeightFog))
SHADER_PROGRAM(HeightFogAtmosphere, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_HeightFogAtmosphere))

Texture2D<float> SceneDepth;

float4 EvaluateHeightFog(Quad_VS2PS input, float3 ambientColor, float3 directionalColor)
{
    float depth = SceneDepth.Load(int3(int2(input.Position.xy), 0));
    float4 viewPosition = mul(float4(input.TexCoord * float2(2.0, -2.0) + float2(-1.0, 1.0), depth, 1.0), fogData.InvProjection);
    if (abs(viewPosition.w) < 1.e-9)
        return float4(0.0, 0.0, 0.0, 1.0);
    viewPosition.xyz /= viewPosition.w;

    float3 receiver = mul(float4(viewPosition.xyz, 1.0), fogData.InvView).xyz;
    float3 cameraToReceiver = receiver - fogData.CameraPosition.xyz;
    float rayLength = length(cameraToReceiver);
    float originHeight = fogData.CameraPosition.w;
    float3 direction;
    if (fogData.Distances.w > 0.0)
    {
        float3 offset = mul(float4(viewPosition.xy, 0.0, 0.0), fogData.InvView).xyz;
        originHeight += offset.y;
        direction = normalize(mul(float4(0.0, 0.0, 1.0, 0.0), fogData.InvView).xyz);
        rayLength = max(viewPosition.z, 0.0);
    }
    else
    {
        direction = cameraToReceiver / max(rayLength, 1.e-8);
    }
    return IntegrateHeightFog(originHeight, direction, rayLength, ambientColor, directionalColor);
}

float4 PS_HeightFog(Quad_VS2PS input) : SV_Target0
{
    return EvaluateHeightFog(input, fogData.FogColorOpacity.rgb, fogData.DirectionalColor.rgb);
}

float4 PS_HeightFogAtmosphere(Quad_VS2PS input) : SV_Target0
{
    float3 sky = AtmosphereFogLighting.Load(int3(0, 0, 0)).rgb;
    float3 sun = AtmosphereFogLighting.Load(int3(1, 0, 0)).rgb;
    return EvaluateHeightFog(input,
        fogData.FogColorOpacity.rgb + sky * fogData.DirectionalColor.w * fogData.AtmosphereAmbientScale.rgb,
        fogData.DirectionalColor.rgb + sun * fogData.DirectionalColor.w);
}
