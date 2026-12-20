#include <Runtime/Level/Actors/Ocean.h>

#include <Runtime/Core/Serialization/Serialization.h>
#include <Runtime/Render/RenderPass/WaterPass.h>

namespace SE
{
    Ocean::Ocean(const SpawnParams& params) : WaterBody(params)
    {
    }

    void Ocean::Serialize(SerializeContext& context)
    {
        WaterBody::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(Ocean, context.otherObj);
        SERIALIZE(GridResolution);
        SERIALIZE(MinGridWorldSize);
        SERIALIZE(MaxLODLevels);
    }

    void Ocean::Deserialize(DeserializeContext& context)
    {
        WaterBody::Deserialize(context);
        DESERIALIZE(GridResolution);
        DESERIALIZE(MinGridWorldSize);
        DESERIALIZE(MaxLODLevels);
    }

    void Ocean::RenderDraw(RenderContext& renderContext)
    {
        MaterialInstance* instance = GetMaterialInstance();
        if (!instance)
        {
            return;
        }
        RegisterWaterDraw(renderContext, instance, true);
        WaterPass::Instance().OceanGrid.Draw(renderContext, instance, *this);
    }
} // namespace SE
