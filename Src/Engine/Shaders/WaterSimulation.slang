SHADER_PROGRAM(InitializeSpectrum, PROGRAM_CS(CS_InitializeSpectrum))
SHADER_PROGRAM(EvolveSpectrum, PROGRAM_CS(CS_EvolveSpectrum))
SHADER_PROGRAM(TransformRows, PROGRAM_CS(CS_TransformRows))
SHADER_PROGRAM(TransformColumns, PROGRAM_CS(CS_TransformColumns))
SHADER_PROGRAM(BuildMips, PROGRAM_CS(CS_BuildMips))

static const float Tau = 6.28318530718;
static const float Gravity = 9.81;

struct SpectrumData
{
    float4 Wind; // speed (m/s), propagation angle (radians), fetch (m), peak enhancement
    float Spread;
    uint Seed;
    uint Band;
    float Time;
};
ConstantBuffer<SpectrumData> spectrum;
RWTexture2D<float4> InitialOutput;
Texture2D<float4> Initial;
Texture2D<float4> InputA;
Texture2D<float4> InputB;
RWTexture2D<float4> OutputA;
RWTexture2D<float4> OutputB;
RWTexture2D<float> OutputMoment;

float2 WaveVector(uint2 cell)
{
    float span = spectrum.Band == 0 ? 512.0 : (spectrum.Band == 1 ? 64.0 : 8.0);
    return (int2((cell + 128u) & 255u) - 128) * (Tau / span);
}

// Independent Gaussian pairs for the two travelling directions. Seed only by lattice point and band.
float2 Gaussian(uint2 cell)
{
    uint state = (cell.x + 256u * cell.y + spectrum.Band * 65536u) ^ spectrum.Seed;
    float2 u;
    [unroll]
    for (uint i = 0; i < 2; ++i)
    {
        state = state * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        u[i] = (float(((word >> 22u) ^ word) >> 9u) + 0.5) / 8388608.0;
    }
    float s, c;
    sincos(Tau * u.y, s, c);
    return sqrt(-2.0 * log(u.x)) * float2(c, s);
}

// Normalized cos^(2s) distribution. Interpolate adjacent integer powers without changing total energy.
float Spreading(float cosine)
{
    float exponent = lerp(16.0, 1.0, spectrum.Spread);
    float v = saturate(0.5 + 0.5 * cosine);
    float d = 1.0 / Tau;
    [unroll]
    for (int i = 1; i <= 16; ++i)
    {
        d *= lerp(1.0, v * (2.0 * i) / (2.0 * i - 1.0), saturate(exponent - (i - 1)));
    }
    return d;
}

[numthreads(8, 8, 1)]
void CS_InitializeSpectrum(uint3 id : SV_DispatchThreadID)
{
    uint2 p = id.xy;
    if (all(p == 0u) || any(p == 128u) || spectrum.Wind.x <= 0.0)
    {
        InitialOutput[p] = 0;
        return;
    }

    float2 k = WaveVector(p);
    float len = length(k);
    float dk = WaveVector(uint2(1, 0)).x;
    float low = 1.0 - smoothstep(Tau / 20.0, Tau / 12.0, len);
    float high = smoothstep(Tau / 2.5, Tau / 1.5, len);
    float window = spectrum.Band == 0 ? low : (spectrum.Band == 1 ? 1.0 - low - high : high);
    window *= 1.0 - smoothstep(Tau / 0.16, Tau / 0.125, len);

    float speed = max(spectrum.Wind.x, 0.001);
    float fetch = spectrum.Wind.z;
    float alpha = 0.076 * pow(speed * speed / (Gravity * fetch), 0.22);
    float peak = 22.0 * pow(Gravity * Gravity / (speed * fetch), 1.0 / 3.0);
    float w = sqrt(Gravity * len);
    float delta = (w / peak - 1.0) / (w <= peak ? 0.07 : 0.09);
    float shape = exp(-0.5 * delta * delta);
    float density = alpha * Gravity * Gravity * pow(w, -5.0) * exp(-1.25 * pow(peak / w, 4.0)) * pow(spectrum.Wind.w, shape);
    float variance = density * Gravity / (2.0 * w * len) * dk * dk * window;
    float direction = dot(k / len, float2(cos(spectrum.Wind.y), sin(spectrum.Wind.y)));
    // The positive time term travels along -k for our positive-exponent spatial synthesis.
    float2 a = Gaussian(p) * (0.5 * sqrt(variance * Spreading(-direction)));
    float2 b = Gaussian((256u - p) & 255u) * (0.5 * sqrt(variance * Spreading(direction)));
    InitialOutput[p] = float4(a, b.x, -b.y);
}

float2 TimesI(float2 z)
{
    return float2(-z.y, z.x);
}

[numthreads(8, 8, 1)]
void CS_EvolveSpectrum(uint3 id : SV_DispatchThreadID)
{
    uint2 p = id.xy;
    float2 k = WaveVector(p);
    float len = length(k);
    float s, c;
    sincos(sqrt(Gravity * len) * spectrum.Time, s, c);
    float4 h0 = Initial.Load(int3(p, 0));
    float2 h = (h0.xy + h0.zw) * c + TimesI(h0.xy - h0.zw) * s;
    float2 unit = k / max(len, 1.e-7);
    float2 dx = -unit.x * TimesI(h);
    float2 dz = -unit.y * TimesI(h);
    float2 hx = k.x * TimesI(h);
    float2 hz = k.y * TimesI(h);
    float2 dxx = k.x * TimesI(dx);
    float2 dzz = k.y * TimesI(dz);
    float2 dxz = k.y * TimesI(dx);
    // Pack two real fields per complex transform. The inverse transform is intentionally unscaled.
    OutputA[p] = float4(h + TimesI(dx), dz + TimesI(hx));
    OutputB[p] = float4(hz + TimesI(dxx), dzz + TimesI(dxz));
}

groupshared float4 WorkA[512];
groupshared float4 WorkB[512];

float4 RotatePairs(float4 v, float c, float s)
{
    return c * v + s * v.yxwz * float4(-1, 1, -1, 1);
}

void TransformLine(uint lane, uint lineIndex, bool columns)
{
    uint2 p = columns ? uint2(lineIndex, lane) : uint2(lane, lineIndex);
    uint2 q = p + (columns ? uint2(0, 128) : uint2(128, 0));
    WorkA[lane] = InputA.Load(int3(p, 0));
    WorkA[lane + 128] = InputA.Load(int3(q, 0));
    WorkB[lane] = InputB.Load(int3(p, 0));
    WorkB[lane + 128] = InputB.Load(int3(q, 0));

    // Stockham autosort. The output of stage eight is back in the first half.
    uint src = 0;
    [unroll]
    for (uint m = 1; m < 256; m <<= 1)
    {
        GroupMemoryBarrierWithGroupSync();
        uint j = lane & (m - 1);
        uint dst = (256 - src) + 2 * lane - j;
        float s, c;
        sincos(0.5 * Tau * j / m, s, c);
        float4 a = WorkA[src + lane];
        float4 b = WorkB[src + lane];
        float4 u = RotatePairs(WorkA[src + lane + 128], c, s);
        float4 v = RotatePairs(WorkB[src + lane + 128], c, s);
        WorkA[dst] = a + u;
        WorkA[dst + m] = a - u;
        WorkB[dst] = b + v;
        WorkB[dst + m] = b - v;
        src = 256 - src;
    }
    GroupMemoryBarrierWithGroupSync();
}

[numthreads(128, 1, 1)]
void CS_TransformRows(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID)
{
    TransformLine(lane.x, group.x, false);
    [unroll]
    for (uint i = 0; i < 2; ++i)
    {
        uint x = lane.x + i * 128;
        OutputA[uint2(x, group.x)] = WorkA[x];
        OutputB[uint2(x, group.x)] = WorkB[x];
    }
}

[numthreads(128, 1, 1)]
void CS_TransformColumns(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID)
{
    TransformLine(lane.x, group.x, true);
    [unroll]
    for (uint i = 0; i < 2; ++i)
    {
        uint y = lane.x + i * 128;
        uint2 pixel = uint2(group.x, y);
        float4 a = WorkA[y];
        float4 b = WorkB[y];
        OutputA[pixel] = float4(a.y, a.x, a.z, b.w);
        OutputB[pixel] = float4(a.w, b.x, b.y, b.z);
        OutputMoment[pixel] = a.w * a.w + b.x * b.x;
    }
}

// Each tile writes two consecutive mips. Averaging the raw second moment
// preserves the slope energy lost when neighboring gradients cancel.
Texture2D<float> InputMoment;
RWTexture2D<float4> NextA;
RWTexture2D<float4> NextB;
RWTexture2D<float> NextMoment;
groupshared float4 TileA[64];
groupshared float4 TileB[64];
groupshared float TileMoment[64];

[numthreads(8, 8, 1)]
void CS_BuildMips(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex)
{
    uint width, height;
    InputA.GetDimensions(width, height);
    uint2 p = id.xy;
    bool valid = all(p < uint2(width, height) / 2);
    if (valid)
    {
        float4 a = 0;
        float4 b = 0;
        float moment = 0;
        [unroll]
        for (uint i = 0; i < 4; ++i)
        {
            int3 q = int3(p * 2 + uint2(i & 1u, i >> 1), 0);
            a += InputA.Load(q);
            b += InputB.Load(q);
            moment += InputMoment.Load(q);
        }
        TileA[lane] = a * 0.25;
        TileB[lane] = b * 0.25;
        TileMoment[lane] = moment * 0.25;
        OutputA[p] = TileA[lane];
        OutputB[p] = TileB[lane];
        OutputMoment[p] = TileMoment[lane];
    }

    // The final 4x4 input only fills four lanes. All lanes must reach the barrier.
    GroupMemoryBarrierWithGroupSync();
    if (valid && ((p.x | p.y) & 1u) == 0)
    {
        NextA[p / 2] = (TileA[lane] + TileA[lane + 1] + TileA[lane + 8] + TileA[lane + 9]) * 0.25;
        NextB[p / 2] = (TileB[lane] + TileB[lane + 1] + TileB[lane + 8] + TileB[lane + 9]) * 0.25;
        NextMoment[p / 2] = (TileMoment[lane] + TileMoment[lane + 1] + TileMoment[lane + 8] + TileMoment[lane + 9]) * 0.25;
    }
}
