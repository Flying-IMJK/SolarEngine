#include "Shaders/Common.slangh"

struct GizmoView
{
    float4 DepthScaleOffset;
};

ParameterBlock<GizmoView> gizmoView;
Texture2D<float> SceneDepth;

struct GizmoInput
{
    float4 Position : POSITION;
    float4 Color : COLOR0;
    float OccludedOpacity : TEXCOORD0;
};

struct GizmoVertex
{
    float4 Position : SV_Position;
    float4 Color : COLOR0;
    float OccludedOpacity : TEXCOORD0;
};

GizmoVertex VS_ActorGizmos(GizmoInput input)
{
    GizmoVertex output;
    output.Position = input.Position;
    output.Color = input.Color;
    output.OccludedOpacity = input.OccludedOpacity;
    return output;
}

float4 PS_ActorGizmos(GizmoVertex input) : SV_Target0
{
    float4 mapping = gizmoView.DepthScaleOffset;
    int2 pixel = int2((input.Position.xy - mapping.zw) * mapping.xy);
    float depth = SceneDepth.Load(int3(pixel, 0));
    float opacity = input.Position.z > depth ? input.OccludedOpacity : 1.0;
    return float4(input.Color.rgb, input.Color.a * opacity);
}

SHADER_PROGRAM(ActorGizmos, PROGRAM_VS(VS_ActorGizmos), PROGRAM_PS(PS_ActorGizmos))
