#include "Shaders/GBuffer.slangh"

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

// Clip in homogeneous space before dividing by w. Near is z = 0 for both projections.
bool TraceScreenRay(float3 origin, float3 direction, float roughness, out float2 hitUV)
{
    hitUV = 0;
    float4 start = mul(float4(origin, 1), SSRView.ViewProjection);
    float4 ray = mul(float4(direction, 0), SSRView.ViewProjection);
    if (start.w <= 0 || start.z <= 0 || start.z >= start.w || any(abs(start.xy) > start.w))
        return false;

    float distanceLimit = SSRView.GBuffer.ViewFar;
    float3 lower = float3(start.xy + start.w, start.z);
    float3 upper = start.w - start.xyz;
    float3 lowerRate = float3(ray.xy + ray.w, ray.z);
    float3 upperRate = ray.w - ray.xyz;
    UNROLL
    for (int axis = 0; axis < 3; ++axis)
    {
        if (lowerRate[axis] < 0)
            distanceLimit = min(distanceLimit, -lower[axis] / lowerRate[axis]);
        if (upperRate[axis] < 0)
            distanceLimit = min(distanceLimit, -upper[axis] / upperRate[axis]);
    }

    float4 end = start + ray * distanceLimit;
    if (end.w <= 0)
        return false;
    float3 p = start.xyz / start.w;
    float3 q = end.xyz / end.w;
    p.xy = p.xy * float2(0.5, -0.5) + 0.5;
    q.xy = q.xy * float2(0.5, -0.5) + 0.5;
    float2 span = abs(q.xy - p.xy) * SSRView.GBuffer.ScreenSize.xy;
    float pixels = max(span.x, span.y);
    if (pixels <= 1.0)
        return false;

    // Device depth, unlike view-space distance, is linear along the projected segment.
    const int steps = 16;
    float3 first = p + (q - p) / pixels;
    float3 increment = (q - first) / steps;
    float mipStep = 8.0 * roughness / steps;
    float tolerance = max(1.5 * abs(increment.z), 0.00001);
    float3 previous = first;
    float previousMip = min(1.0, SSRView.LastMip);
    float previousDelta = first.z - FurthestHZB.SampleLevel(SamplerPointClamp, first.xy * SSRView.HZBScale, previousMip);

    LOOP
    for (int group = 0; group < steps; group += 4)
    {
        float3 samples[4];
        float depths[4];
        float levels[4];
        UNROLL
        for (int i = 0; i < 4; ++i)
        {
            int index = group + i;
            samples[i] = first + (index + 1) * increment;
            levels[i] = min(floor(1.0 + (index / 2) * mipStep), SSRView.LastMip);
            depths[i] = FurthestHZB.SampleLevel(SamplerPointClamp, samples[i].xy * SSRView.HZBScale, levels[i]);
        }

        UNROLL
        for (int j = 0; j < 4; ++j)
        {
            float delta = samples[j].z - depths[j];
            if (previousDelta <= 0 && delta >= 0 && delta <= tolerance && depths[j] < 1.0)
            {
                // Compare both endpoints on the finer level at a mip boundary.
                float refined = delta;
                if (levels[j] != previousMip)
                    refined = samples[j].z - FurthestHZB.SampleLevel(SamplerPointClamp, samples[j].xy * SSRView.HZBScale, previousMip);
                if (refined >= 0 && refined <= tolerance)
                {
                    float t = 0;
                    if (previousDelta != refined)
                        t = saturate(previousDelta / (previousDelta - refined));
                    hitUV = lerp(previous.xy, samples[j].xy, t);
                    return true;
                }
            }
            previous = samples[j];
            previousDelta = delta;
            previousMip = levels[j];
        }
    }
    return false;
}

float4 PS_Trace(Quad_VS2PS input) : SV_Target0
{
    int3 pixel = int3(int2(input.Position.xy), 0);
    float4 attributes = GBuffer2.Load(pixel);
    uint shadingModel = uint(round(attributes.a * 255.0));
    bool receiver = shadingModel == SHADING_MODEL_LIT || shadingModel == SHADING_MODEL_FOLIAGE;
    if (SSRView.Surface == 1)
        receiver = shadingModel == SHADING_MODEL_WATER;
    float roughness = attributes.r;
    if (!receiver || roughness >= 0.8)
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
    // Underwater needs the original hit depth to integrate the reflected water segment.
    if (SSRView.Surface == 1 && GBuffer1.Load(pixel).a > 0.5)
        return float4(hitUV, 0, weight);
    float3 radiance = SceneColor.SampleLevel(SamplerLinearClamp, hitUV, 0).rgb;
    return float4(radiance * weight, weight);
}
