#include "Shaders/Common.slangh"
#include "Shaders/GBuffer.slangh"
#include "Shaders/BRDF.slangh"
#include "Shaders/QuadCommon.slangh"
#include "Shaders/EnvironmentCube.slangh"

SHADER_PROGRAM(PrepareSource, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_PrepareSource))
SHADER_PROGRAM(DownsampleFace, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_DownsampleFace))
SHADER_PROGRAM(IntegrateGF, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_IntegrateGF))
SHADER_PROGRAM(ProjectDiffuse, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_ProjectDiffuse))
SHADER_PROGRAM(FilterSpecular, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_FilterSpecular))
SHADER_PROGRAM(ApplyEnvironment, PROGRAM_VS(VS_Quad), PROGRAM_PS(PS_ApplyEnvironment))

TextureCube<float4> Environment;
Texture2D<float4> DiffuseSH;
Texture2D<float4> PreviousFaceMip;
Texture2D<float4> PreIntegratedGF;

struct FilterData
{
    uint Face;
    uint Mip;
    float LastMip;
    float SourceSize;
    float3 LowerHemisphereColor;
    uint LowerHemisphereIsSolidColor;
};
ConstantBuffer<FilterData> filterData;

struct EnvironmentData
{
    GBufferData GBuffer;
    float3 Color;
    float LastMip;
    float4 OrthoViewDirection;
};
ConstantBuffer<EnvironmentData> lighting;

float4 PS_PrepareSource(Quad_VS2PS input) : SV_Target0
{
    float3 direction = CubeFaceDirection(filterData.Face, input.TexCoord);
    if (filterData.LowerHemisphereIsSolidColor != 0 && direction.y < 0)
        return float4(filterData.LowerHemisphereColor, 1);

    uint width, height, levels;
    Environment.GetDimensions(0, width, height, levels);
    float scale = max(float(width) / filterData.SourceSize, 1.0);
    float lod = min(floor(log2(scale)), float(levels - 1));
    // Cover the footprint even when a large specified cube has no imported mips.
    // A bilinear tap covers a 2x2 block at its center (exact for power-of-two faces).
    uint side = uint(ceil(scale * exp2(-lod) * 0.5));
    if (side == 1)
        return Environment.SampleLevel(SamplerLinearClamp, direction, lod);

    float3 sum = 0;
    for (uint y = 0; y < side; ++y)
    for (uint x = 0; x < side; ++x)
    {
        float2 offset = ((float2(x, y) + 0.5) / side - 0.5) / filterData.SourceSize;
        sum += Environment.SampleLevel(SamplerLinearClamp, CubeFaceDirection(filterData.Face, input.TexCoord + offset), lod).rgb;
    }
    return float4(sum / (side * side), 1);
}

float4 PS_DownsampleFace(Quad_VS2PS input) : SV_Target0
{
    // One bilinear sample at the center of the four parent texels.
    return PreviousFaceMip.SampleLevel(SamplerLinearClamp, input.TexCoord, 0);
}

float3 SampleEnvironment(float3 direction, float lod)
{
    // SamplerLinearClamp filters within a level and selects the nearest mip.
    return lerp(Environment.SampleLevel(SamplerLinearClamp, direction, floor(lod)).rgb,
                Environment.SampleLevel(SamplerLinearClamp, direction, ceil(lod)).rgb, frac(lod));
}

float3 SampleGGXHalfVector(uint index, uint count, float roughness)
{
    float phi = 2.0 * PI * float(index) / count;
    float xi = float(reversebits(index)) * 2.3283064365386963e-10;
    float alpha = roughness * roughness;
    float cosTheta = sqrt((1.0 - xi) / ((1.0 - xi) + alpha * alpha * xi));
    float sinTheta = sqrt(saturate(1.0 - cosTheta * cosTheta));
    return float3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
}

float4 PS_IntegrateGF(Quad_VS2PS input) : SV_Target0
{
    float NoV = input.TexCoord.x;
    float roughness = input.TexCoord.y;
    float3 v = float3(sqrt(saturate(1.0 - NoV * NoV)), 0, NoV);
    float2 ab = 0;
    const uint samples = 128;
    for (uint i = 0; i < samples; ++i)
    {
        float3 h = SampleGGXHalfVector(i, samples, roughness);
        float VoH = saturate(dot(v, h));
        float NoL = 2.0 * VoH * h.z - NoV;
        if (NoL > 0)
        {
            float weight = 4.0 * NoL * VoH / h.z * Vis_SmithJointApprox(roughness, NoV, NoL);
            float fc = Pow5(1.0 - VoH);
            ab += float2(1.0 - fc, fc) * weight;
        }
    }
    return float4(ab / samples, 0, 1);
}

float SHBasis(uint index, float3 n)
{
    switch (index)
    {
    case 0: return 0.28209479;
    case 1: return 0.48860251 * n.y;
    case 2: return 0.48860251 * n.z;
    case 3: return 0.48860251 * n.x;
    case 4: return 1.09254843 * n.x * n.y;
    case 5: return 1.09254843 * n.y * n.z;
    case 6: return 0.31539157 * (3.0 * n.z * n.z - 1.0);
    case 7: return 1.09254843 * n.x * n.z;
    default: return 0.54627422 * (n.x * n.x - n.y * n.y);
    }
}

// One output texel per real SH coefficient. Weight each sample by its cube solid angle.
float4 PS_ProjectDiffuse(Quad_VS2PS input) : SV_Target0
{
    uint coefficient = uint(input.Position.x);
    const uint side = 32;
    float3 sum = 0;
    float weightSum = 0;
    uint width, height, levels;
    Environment.GetDimensions(0, width, height, levels);
    float lod = clamp(log2(float(width) / side), 0.0, float(levels - 1));
    for (uint face = 0; face < 6; ++face)
    for (uint y = 0; y < side; ++y)
    for (uint x = 0; x < side; ++x)
    {
        float2 uv = (float2(x, y) + 0.5) / side;
        float2 p = 2.0 * uv - 1.0;
        float invLength = rsqrt(1.0 + dot(p, p));
        float weight = invLength * invLength * invLength;
        float3 dir = CubeFaceDirection(face, uv);
        sum += Environment.SampleLevel(SamplerLinearClamp, dir, lod).rgb * (weight * SHBasis(coefficient, dir));
        weightSum += weight;
    }
    // Clamped cosine convolution divided by Lambert's pi, for bands 0, 1 and 2.
    float band = coefficient == 0 ? 1.0 : (coefficient < 4 ? 2.0 / 3.0 : 0.25);
    return float4(sum * (4.0 * PI * band / weightSum), 0);
}

float4 PS_FilterSpecular(Quad_VS2PS input) : SV_Target0
{
    float3 n = CubeFaceDirection(filterData.Face, input.TexCoord);
    float roughness = saturate(ProbeRoughnessFromMip(filterData.Mip, filterData.LastMip));
    if (filterData.Mip == 0)
        return Environment.SampleLevel(SamplerLinearClamp, n, 0);

    float3 tangent = normalize(cross(abs(n.z) < 0.999 ? float3(0, 0, 1) : float3(1, 0, 0), n));
    float3 bitangent = cross(n, tangent);
    float texelSolidAngle = 2.0 * (4.0 * PI) / (6.0 * filterData.SourceSize * filterData.SourceSize);
    float3 sum = 0;
    float weight = 0;
    const uint samples = 128;
    for (uint i = 0; i < samples; ++i)
    {
        float3 localH = SampleGGXHalfVector(i, samples, roughness);
        float3 h = tangent * localH.x + bitangent * localH.y + n * localH.z;
        float3 l = reflect(-n, h);
        float NoL = saturate(dot(n, l));
        if (NoL > 0)
        {
            // V equals N during prefiltering, so the reflected-direction PDF reduces to D / 4.
            float pdf = 0.25 * D_GGX(roughness, localH.z);
            float lod = 0.5 * log2(rcp(max(samples * pdf * texelSolidAngle, 1.e-12)));
            sum += SampleEnvironment(l, clamp(lod, 0.0, filterData.LastMip)) * NoL;
            weight += NoL;
        }
    }
    return float4(sum / max(weight, 1.e-6), 1);
}

float3 EvaluateLitEnvironment(GBufferSample surface)
{
    float3 n = normalize(surface.Normal);
    float3 diffuse = 0;
    UNROLL
    for (uint i = 0; i < 9; ++i)
    {
        diffuse += DiffuseSH.Load(int3(i, 0, 0)).rgb * SHBasis(i, n);
    }
    float3 v = lighting.OrthoViewDirection.w > 0 ? lighting.OrthoViewDirection.xyz : normalize(lighting.GBuffer.ViewPos - surface.WorldPos);
    float3 r = reflect(-v, n);
    float roughness = saturate(surface.Roughness);
    float NoV = saturate(dot(n, v));
    float3 specular = SampleEnvironment(r, ProbeMipFromRoughness(roughness, lighting.LastMip));
    float ao = saturate(surface.AO);
    float specularOcclusion = saturate(pow(max(NoV + ao, 1.e-6), roughness * roughness) - 1.0 + ao);
    return max(diffuse, 0) * GetDiffuseColor(surface) * ao
         + specular * EnvBRDF(PreIntegratedGF, GetSpecularColor(surface), roughness, NoV) * specularOcclusion;
}

float4 PS_ApplyEnvironment(Quad_VS2PS input) : SV_Target0
{
    GBufferSample surface = SampleGBuffer(lighting.GBuffer, input.TexCoord);
    float3 response = 0;
    switch (surface.ShadingModel)
    {
    case SHADING_MODEL_LIT:
        response = EvaluateLitEnvironment(surface);
        break;
    default:
        break;
    }
    return float4(response * lighting.Color, 0);
}
