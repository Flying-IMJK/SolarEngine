#pragma once

#include "Runtime/Core/Math/Vector4.h"
#include "Runtime/Core/Types/Variable.h"
#include "Runtime/Core/Types/Collections/List.h"

namespace SE
{
    struct Viewport;
    struct RenderContext;

    // One batch per scene view. No actor references survive the collection step.
    class ActorDebugDraw
    {
    public:
        struct Vertex
        {
            Float4 Position;
            Float4 Color;
            float  OccludedOpacity;
        };

        const RenderContext& Context;
        const Viewport&      Output;
        List<Vertex>         Vertices;
        const List<int32>*   Selection = nullptr;
        bool                 Selected = false;
        int32                Face = -1;
        
        void Line(const Float3& a, const Float3& b, const Float4& color, float width = 1.5f);
        void WireBox(const Float3 corners[8], const Float4& color, float width);
        void Quad(const Float3& center, const Float3& u, const Float3& v, const Float4& color);
        void Point(const Float3& center, const Float4& color);

    private:
        Float4 Project(const Float3& point) const;
    };
    
}