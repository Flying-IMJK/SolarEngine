SHADER_PROGRAM(BuildGrid, PROGRAM_CS(CS_BuildGrid))
SHADER_PROGRAM(BlurGrid, PROGRAM_CS(CS_BlurGrid))
SHADER_PROGRAM(ResolveEV, PROGRAM_CS(CS_ResolveEV))

struct LocalExposureData
{
    int2 ImageSize;
    int TileSize;
    int Bins;
    int2 GridSize;
    float HighlightContrast;
    float ShadowContrast;
    float DetailStrength;
    float MaxCorrectionEV;
    float2 Padding;
};
ConstantBuffer<LocalExposureData> data;
Texture2D<float4> SceneColor;
Texture2D<float4> Exposure;
Texture3D<float4> GridInput;
RWTexture3D<float4> GridOutput;
SamplerState GridSampler;
RWTexture2D<float> CorrectionOutput;

bool ReadSceneEV(int2 pixel, out float ev)
{
    float3 rgb = SceneColor.Load(int3(pixel, 0)).rgb;
    float y = dot(max(rgb, 0.0), float3(0.2126, 0.7152, 0.0722));
    float scale = Exposure.Load(int3(0, 0, 0)).x;
    ev = 0.0;
    if (any(isnan(rgb)) || any(isinf(rgb)) || !(y > 0.0) || isinf(y) || !(scale > 0.0) || isinf(scale))
        return false;
    // Store stops relative to middle gray. Taking logs separately also avoids overflow in y * scale.
    ev = clamp(log2(y) + log2(scale) - log2(0.18), -32.0, 32.0);
    return true;
}

// Two stops per slice. The outer slices also collect the tails of the luminance distribution.
float RangeBin(float ev)
{
    return clamp(ev * 0.5 + 0.5 * (data.Bins - 1), 0.0, float(data.Bins - 1));
}

groupshared int SumEV[16];
groupshared uint Count[16];

[numthreads(8, 8, 1)]
void CS_BuildGrid(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID, uint lane : SV_GroupIndex)
{
    if (lane < 16)
    {
        SumEV[lane] = 0;
        Count[lane] = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    int2 origin = int2(group.xy) * data.TileSize;
    int2 end = min(origin + data.TileSize, data.ImageSize);
    for (int y = origin.y + int(thread.y); y < end.y; y += 8)
    {
        for (int x = origin.x + int(thread.x); x < end.x; x += 8)
        {
            float ev;
            if (ReadSceneEV(int2(x, y), ev))
            {
                uint bin = uint(RangeBin(ev) + 0.5);
                // 1/256 EV quantization keeps even a full 64x64 tile within signed 32-bit atomics.
                InterlockedAdd(SumEV[bin], int(round(ev * 256.0)));
                InterlockedAdd(Count[bin], 1u);
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();

    if (lane < 16)
    {
        int sum = 0;
        uint count = 0;
        for (int i = 0; i < 16; ++i)
        {
            sum += SumEV[i];
            count += Count[i];
        }
        // XY is the range-conditioned distribution. ZW is the ordinary spatial distribution.
        GridOutput[uint3(group.xy, lane)] = float4(SumEV[lane] / 256.0, Count[lane], sum / 256.0, count);
    }
}

[numthreads(8, 8, 1)]
void CS_BlurGrid(uint3 id : SV_DispatchThreadID)
{
    if (any(int2(id.xy) >= data.GridSize))
        return;
    float4 sum = 0.0;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            int2 xy = clamp(int2(id.xy) + int2(x, y), int2(0), data.GridSize - 1);
            float weight = float((2 - abs(x)) * (2 - abs(y)));
            int z = int(id.z);
            float4 center = GridInput.Load(int4(xy, z, 0));
            float2 below = GridInput.Load(int4(xy, max(z - 1, 0), 0)).xy;
            float2 above = GridInput.Load(int4(xy, min(z + 1, data.Bins - 1), 0)).xy;
            sum += weight * float4((below + 2.0 * center.xy + above) * 0.25, center.zw);
        }
    }
    GridOutput[id] = sum / 16.0;
}

[numthreads(8, 8, 1)]
void CS_ResolveEV(uint3 id : SV_DispatchThreadID)
{
    if (any(int2(id.xy) >= data.ImageSize))
        return;
    float ev;
    float correction = 0.0;
    if (ReadSceneEV(int2(id.xy), ev))
    {
        float2 xy = (float2(id.xy) + 0.5) / (float2(data.GridSize) * data.TileSize);
        float z = (RangeBin(ev) + 0.5) / data.Bins;
        float4 cell = GridInput.SampleLevel(GridSampler, float3(xy, z), 0);
        if (cell.w > 0.0)
        {
            float spatial = cell.z / cell.w;
            float bilateral = cell.y > 0.0 ? cell.x / cell.y : ev;
            float baseEV = lerp(bilateral, spatial, 0.1);
            float contrast = baseEV >= 0.0 ? data.HighlightContrast : data.ShadowContrast;
            correction = baseEV * (contrast - 1.0) + (ev - baseEV) * (data.DetailStrength - 1.0);
        }
    }
    CorrectionOutput[id.xy] = isfinite(correction) ? clamp(correction, -data.MaxCorrectionEV, data.MaxCorrectionEV) : 0.0;
}
