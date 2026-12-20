#pragma once

#include <Runtime/Level/Actor.h>
#include <Runtime/Render/RenderFeatures/WaterSimulationRender.h>

namespace SE
{
    /// Scene-wide wind spectrum. Registration order selects the active provider.
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Water/Water Simulation\")"))
    class SE_API_RUNTIME WaterSimulation : public Actor
    {
        SCRIPTING_TYPE(WaterSimulation);
        SE_DEFINE_CLASS(WaterSimulation, Actor);

    public:
        SE_FIELD(API(Attributes="EditorOrder(10), EditorDisplay(\"Wind\", \"Wind Speed (m/s)\"), Limit(0)"))
        float WindSpeed = 8.0f;

        SE_FIELD(API(Attributes="EditorOrder(11), EditorDisplay(\"Wind\", \"Wind Direction (deg)\"), Limit(-360, 360)"))
        float WindDirection = 30.0f;

        SE_FIELD(API(Attributes="EditorOrder(12), EditorDisplay(\"Wind\", \"Fetch (m)\"), Limit(1)"))
        float Fetch = 10000.0f;

        SE_FIELD(API(Attributes="EditorOrder(13), EditorDisplay(\"Spectrum\", \"Peak Enhancement\"), Limit(1, 10)"))
        float PeakEnhancement = 3.3f;

        SE_FIELD(API(Attributes="EditorOrder(14), EditorDisplay(\"Spectrum\", \"Directional Spread\"), Limit(0, 1)"))
        float DirectionalSpread = 0.5f;

        SE_FIELD(API(Attributes="EditorOrder(15), EditorDisplay(\"Simulation\", \"Time Scale\"), Limit(0)"))
        float TimeScale = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(16), EditorDisplay(\"Simulation\", \"Random Seed\"), Limit(0)"))
        int32 RandomSeed = 42;

        SE_FIELD(API(Attributes="EditorOrder(17), EditorDisplay(\"Swells\", \"Amplitude\"), Limit(0)"))
        float SwellsAmplitude = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(18), EditorDisplay(\"Swells\", \"Choppiness\"), Limit(0)"))
        float SwellsChoppiness = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(19), EditorDisplay(\"Waves\", \"Amplitude\"), Limit(0)"))
        float WavesAmplitude = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(20), EditorDisplay(\"Waves\", \"Choppiness\"), Limit(0)"))
        float WavesChoppiness = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(21), EditorDisplay(\"Ripples\", \"Amplitude\"), Limit(0)"))
        float RipplesAmplitude = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(22), EditorDisplay(\"Ripples\", \"Choppiness\"), Limit(0)"))
        float RipplesChoppiness = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(23), EditorDisplay(\"Foam\", \"Threshold\"), Limit(0)"))
        float FoamThreshold = 0.4f;

        SE_FIELD(API(Attributes="EditorOrder(24), EditorDisplay(\"Foam\", \"Generation\"), Limit(0)"))
        float FoamGeneration = 1.0f;

        SE_FIELD(API(Attributes="EditorOrder(25), EditorDisplay(\"Foam\", \"Decay\"), Limit(0)"))
        float FoamDecay = 0.5f;

        WaterSimulationRender Simulation;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;

    protected:
        void OnEnable() override;
        void OnDisable() override;
    };
} // namespace SE
