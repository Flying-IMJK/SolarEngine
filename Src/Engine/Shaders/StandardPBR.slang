#define MATERIAL 0
#define USE_PER_VIEW_CONSTANTS 1

#include "Shaders/Common.hlsl"
#include "Shaders/MaterialCommon.hlsl"
#include "Shaders/GBufferCommon.hlsl"

ParameterBlock<PreObjectData> ObjectData;

[ShadeColorParam("Base Color")]
float4 BaseColor = float4(1, 1, 1, 1);
[ShadeParam("Metallic")]
float Metallic = 1;
[ShadeParam("Roughness")]
float Roughness = 1;
[ShadeParam("AO Strength")]
float AOStrength = 1;
[ShadeParam("Normal Strength")]
float NormalStrength = 1;
[ShadeParam("UV Scale")]
float2 UVScale = float2(1, 1);
[ShadeParam("UV Offset")]
float2 UVOffset = float2(0, 0);
[ShadeParam("Use Emissive")]
bool UseEmissive = false;
[ShadeColorParam("Emissive Color")]
float4 EmissiveColor = float4(1, 1, 1, 1);
[ShadeParam("Emissive Strength")]
float EmissiveStrength = 1;

[ShadeParam("Base Color Texture")]
Texture2D BaseColorTexture;
[ShadeParam("Normal Texture")]
Texture2D NormalTexture;
[ShadeParam("ORM Texture")]
Texture2D ORMTexture;
[ShadeParam("Emissive Texture")]
Texture2D EmissiveTexture;

struct VertexOutput
{
    float4 Position : SV_Position;
    float2 TexCoord : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float4 WorldTangent : TEXCOORD2;
};

VertexOutput VS_GBuffer(ModelInput input)
{
    VertexOutput output;
#if USE_INSTANCING
    float4x4 world = float4x4(
        float4(input.InstanceTransform1.xyz, 0),
        float4(input.InstanceTransform2.xyz, 0),
        float4(input.InstanceTransform3.xyz, 0),
        float4(input.InstanceOrigin.xyz, 1));
#else
    float4x4 world = ObjectData.WorldMatrix;
#endif
    float3 worldPosition = mul(float4(input.Position, 1), world).xyz;
    output.Position = mul(float4(worldPosition, 1), ViewProjectionMatrix);
    output.TexCoord = input.TexCoord;

    // Mesh normals and tangents use the engine's unsigned packed representation.
    float3 normal = input.Normal.xyz * 2.0 - 1.0;
    float3 tangent = input.Tangent.xyz * 2.0 - 1.0;
    float bitangentSign = input.Tangent.w ? -1.0 : 1.0;

    // Cofactors give the inverse-transpose normal direction after normalization.
    // Restore the determinant sign for mirrored transforms; tangents use the world matrix.
    float3x3 normalMatrix = float3x3(
        cross(world[1].xyz, world[2].xyz),
        cross(world[2].xyz, world[0].xyz),
        cross(world[0].xyz, world[1].xyz));
    output.WorldNormal = normalize(mul(normal, normalMatrix) * ObjectData.WorldDeterminantSign);
    output.WorldTangent.xyz = normalize(mul(tangent, (float3x3)world));
    output.WorldTangent.w = bitangentSign * ObjectData.WorldDeterminantSign;
    return output;
}

GBufferOutput PS_GBuffer(VertexOutput input)
{
    float2 uv = input.TexCoord * UVScale + UVOffset;
    float3 baseColor = BaseColorTexture.Sample(SamplerLinearWrap, uv).rgb * BaseColor.rgb;
    float3 orm = ORMTexture.Sample(SamplerLinearWrap, uv).rgb;

    // Match the existing normal-map decoding, including two-channel normal textures.
    float2 normalXY = NormalTexture.Sample(SamplerLinearWrap, uv).rg * 2.0 - 1.0;
    float3 tangentNormal = float3(normalXY, sqrt(saturate(1.0 - dot(normalXY, normalXY))));
    tangentNormal.xy *= max(NormalStrength, 0.0);
    tangentNormal = NormalStrength > 0.0 ? normalize(tangentNormal) : float3(0, 0, 1);

    float3 N = normalize(input.WorldNormal);
    float3 T = normalize(input.WorldTangent.xyz - N * dot(N, input.WorldTangent.xyz));
    float3 B = cross(N, T) * input.WorldTangent.w;
    float3 worldNormal = normalize(mul(tangentNormal, float3x3(T, B, N)));

    GBufferOutput output;
    output.Light = float4(0, 0, 0, 1);
    BRANCH
    if (UseEmissive)
    {
        output.Light.rgb = EmissiveTexture.Sample(SamplerLinearWrap, uv).rgb *
            EmissiveColor.rgb * max(EmissiveStrength, 0.0);
    }
    output.RT0 = float4(saturate(baseColor), lerp(1.0, orm.r, saturate(AOStrength)));
    output.RT1 = float4(EncodeNormal(worldNormal), SHADING_MODEL_LIT * (1.0 / 3.0));
    // Keep perceptual roughness above zero for GGX. Specular 0.5 gives dielectric F0 = 0.04.
    output.RT2 = float4(clamp(orm.g * Roughness, 0.04, 1.0), saturate(orm.b * Metallic), 0.5, 0);
    output.RT3 = 0;
    return output;
}

float4 VS_Depth(ModelInput_PosOnly input) : SV_Position
{
#if USE_INSTANCING
    float4x4 world = float4x4(
        float4(input.InstanceTransform1.xyz, 0),
        float4(input.InstanceTransform2.xyz, 0),
        float4(input.InstanceTransform3.xyz, 0),
        float4(input.InstanceOrigin.xyz, 1));
#else
    float4x4 world = ObjectData.WorldMatrix;
#endif
    float3 worldPosition = mul(float4(input.Position, 1), world).xyz;
    return mul(float4(worldPosition, 1), ViewProjectionMatrix);
}

// Graphics Programs require a pixel entry even when only writing depth.
void PS_Depth(float4 position : SV_Position) {}

SHADER_PROGRAM(GBuffer, SHADER_VS(VS_GBuffer), SHADER_PS(PS_GBuffer))
SHADER_PROGRAM(GBufferInstanced, SHADER_VS(VS_GBuffer), SHADER_PS(PS_GBuffer), SHADER_MACRO(USE_INSTANCING))
SHADER_PROGRAM(Depth, SHADER_VS(VS_Depth), SHADER_PS(PS_Depth))
SHADER_PROGRAM(DepthInstanced, SHADER_VS(VS_Depth), SHADER_PS(PS_Depth), SHADER_MACRO(USE_INSTANCING))
