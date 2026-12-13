#include "ActorGizmos.h"

#include "Runtime/Graphics/Viewport.h"
#include "Runtime/Render/RenderContext.h"

namespace SE
{
    Float4 ActorDebugDraw::Project(const Float3& point) const
    {
        Float4 clip;
        Float3::Transform(point - Context.view.Origin, Context.view.ViewProjection(), clip);
        return clip;
    }

    void ActorDebugDraw::Line(const Float3& a, const Float3& b, const Float4& color, float width)
    {
        Float4 p = Project(a);
        Float4 q = Project(b);
        // Clip before dividing by W, especially when viewing a volume from inside.
        if (p.Z < 0 && q.Z < 0)
        {
            return;
        }
        if (p.Z < 0)
        {
            p = Float4::Lerp(p, q, p.Z / (p.Z - q.Z));
        }
        else if (q.Z < 0)
        {
            q = Float4::Lerp(q, p, q.Z / (q.Z - p.Z));
        }
        if (p.W <= 0 || q.W <= 0)
        {
            return;
        }

        const float dx = (q.X / q.W - p.X / p.W) * Output.Width;
        const float dy = (q.Y / q.W - p.Y / p.W) * Output.Height;
        const float length = Math::Sqrt(dx * dx + dy * dy);
        if (length <= Math::ZeroTolerance)
        {
            return;
        }

        const Float4 offset(-dy * width / (length * Output.Width), dx * width / (length * Output.Height), 0, 0);
        const float hidden = Selected ? 0.25f : 0.0f;
        const Vertex v0{p - offset * p.W, color, hidden};
        const Vertex v1{p + offset * p.W, color, hidden};
        const Vertex v2{q + offset * q.W, color, hidden};
        const Vertex v3{q - offset * q.W, color, hidden};
        const Vertex quad[] = {v0, v1, v2, v0, v2, v3};
        Vertices.Add(quad, 6);
    }

    void ActorDebugDraw::WireBox(const Float3 corners[8], const Float4& color, float width)
    {
        for (int32 i = 0; i < 4; i++)
        {
            const int32 next = (i + 1) % 4;
            Line(corners[i], corners[next], color, width);
            Line(corners[4 + i], corners[4 + next], color, width);
            Line(corners[i], corners[4 + i], color, width);
        }
    }

    void ActorDebugDraw::Quad(const Float3& center, const Float3& u, const Float3& v, const Float4& color)
    {
        const Vertex a{Project(center - u - v), color, 0.5f};
        const Vertex b{Project(center + u - v), color, 0.5f};
        const Vertex c{Project(center + u + v), color, 0.5f};
        const Vertex d{Project(center - u + v), color, 0.5f};
        const Vertex quad[] = {a, b, c, a, c, d};
        Vertices.Add(quad, 6);
    }

    void ActorDebugDraw::Point(const Float3& center, const Float4& color)
    {
        const Float4 p = Project(center);
        if (p.W <= 0 || p.Z < 0 || p.Z > p.W)
        {
            return;
        }
        // A fixed six-pixel radius keeps the control usable at any zoom level.
        const float diameter = 12.0f * p.W;
        Float4 prev = p + Float4(diameter / Output.Width, 0, 0, 0);
        for (int32 i = 1; i <= 16; i++)
        {
            const float angle = i * (Math::PI / 8.0f);
            const Float4 next = p + Float4(Math::Cos(angle) * diameter / Output.Width, Math::Sin(angle) * diameter / Output.Height, 0, 0);
            Vertices.Add(Vertex{p, color, 1.0f});
            Vertices.Add(Vertex{prev, color, 1.0f});
            Vertices.Add(Vertex{next, color, 1.0f});
            prev = next;
        }
    }
    
}