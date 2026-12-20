#include <Runtime/Level/Actors/WaterSimulation.h>

#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Level/Scene/Scene.h>

namespace SE
{
    WaterSimulation::WaterSimulation(const SpawnParams& params) : Actor(params)
    {
    }

    void WaterSimulation::OnEnable()
    {
        GetScene()->Rendering.AddWaterSimulation(this);
        Actor::OnEnable();
    }

    void WaterSimulation::OnDisable()
    {
        GetScene()->Rendering.RemoveWaterSimulation(this);
        Simulation.Release();
        Actor::OnDisable();
    }

    void WaterSimulation::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(WaterSimulation, context.otherObj);
        SERIALIZE(WindSpeed);
        SERIALIZE(WindDirection);
        SERIALIZE(Fetch);
        SERIALIZE(PeakEnhancement);
        SERIALIZE(DirectionalSpread);
        SERIALIZE(TimeScale);
        SERIALIZE(RandomSeed);
        SERIALIZE(SwellsAmplitude);
        SERIALIZE(SwellsChoppiness);
        SERIALIZE(WavesAmplitude);
        SERIALIZE(WavesChoppiness);
        SERIALIZE(RipplesAmplitude);
        SERIALIZE(RipplesChoppiness);
        SERIALIZE(FoamThreshold);
        SERIALIZE(FoamGeneration);
        SERIALIZE(FoamDecay);
    }

    void WaterSimulation::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE(WindSpeed);
        DESERIALIZE(WindDirection);
        DESERIALIZE(Fetch);
        DESERIALIZE(PeakEnhancement);
        DESERIALIZE(DirectionalSpread);
        DESERIALIZE(TimeScale);
        DESERIALIZE(RandomSeed);
        DESERIALIZE(SwellsAmplitude);
        DESERIALIZE(SwellsChoppiness);
        DESERIALIZE(WavesAmplitude);
        DESERIALIZE(WavesChoppiness);
        DESERIALIZE(RipplesAmplitude);
        DESERIALIZE(RipplesChoppiness);
        DESERIALIZE(FoamThreshold);
        DESERIALIZE(FoamGeneration);
        DESERIALIZE(FoamDecay);
    }
} // namespace SE
