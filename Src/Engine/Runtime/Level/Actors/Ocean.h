#pragma once

#include <Runtime/Level/Actors/Water.h>

namespace SE
{
    SE_ENUM(Reflect, API())
    enum class OceanGridResolution
    {
        Grid32  = 32,
        Grid64  = 64,
        Grid128 = 128,
        Grid256 = 256
    };

    /// A horizontal ocean at the actor's world Y. Each view centers its own grid.
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Water/Ocean\")"))
    class SE_API_RUNTIME Ocean : public WaterBody
    {
        SCRIPTING_TYPE(Ocean);
        SE_DEFINE_CLASS(Ocean, WaterBody);

    public:
        SE_FIELD(API(Attributes="EditorOrder(10), EditorDisplay(\"Geometry Clipmap\", \"Grid Resolution\")"))
        OceanGridResolution GridResolution = OceanGridResolution::Grid128;

        /// Side length of the finest grid in meters, independent of its resolution.
        SE_FIELD(API(Attributes="EditorOrder(11), EditorDisplay(\"Geometry Clipmap\", \"Min Grid WorldSize\"), Limit(0.01f)"))
        float MinGridWorldSize = 16.0f;

        SE_FIELD(API(Attributes="EditorOrder(12), EditorDisplay(\"Geometry Clipmap\", \"Max LOD Levels\"), Limit(1, 16)"))
        int32 MaxLODLevels = 13;

        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;
        void RenderDraw(RenderContext& renderContext) override;
    };
} // namespace SE
