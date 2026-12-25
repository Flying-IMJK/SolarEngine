#include <Runtime/Level/Actors/Spline.h>

#include <Runtime/Core/Serialization/Serialization.h>

namespace SE
{
    bool SplinePoint::operator==(const SplinePoint& other) const
    {
        return LocalTransform == other.LocalTransform && TangentIn == other.TangentIn && TangentOut == other.TangentOut && Type == other.Type;
    }

    Spline::Spline(const SpawnParams& params) : Actor(params)
    {
        m_Points.Resize(2);
        m_Points[1].LocalTransform.Translation = Float3::Forward * 100.0f;
        UpdateSpline();
    }

    int32 Spline::GetSegmentCount() const
    {
        if (m_Points.Count() < 2)
        {
            return 0;
        }
        if (m_ClosedLoop)
        {
            return m_Points.Count();
        }
        return m_Points.Count() - 1;
    }

    void Spline::SetClosedLoop(bool value)
    {
        if (value != m_ClosedLoop)
        {
            m_ClosedLoop = value;
            UpdateSpline();
        }
    }

    void Spline::SetPoints(const List<SplinePoint>& value)
    {
        if (m_Points != value)
        {
            m_Points = value;
            UpdateSpline();
        }
    }

    void Spline::AddPoint(const SplinePoint& point)
    {
        m_Points.Add(point);
        UpdateSpline();
    }

    bool Spline::InsertPoint(int32 index, const SplinePoint& point)
    {
        if (index < 0 || index > m_Points.Count())
        {
            return false;
        }
        m_Points.Insert(index, point);
        UpdateSpline();
        return true;
    }

    bool Spline::SetPoint(int32 index, const SplinePoint& point)
    {
        if (!m_Points.IsValidIndex(index))
        {
            return false;
        }
        if (m_Points[index] != point)
        {
            m_Points[index] = point;
            UpdateSpline();
        }
        return true;
    }

    bool Spline::RemovePoint(int32 index)
    {
        if (!m_Points.IsValidIndex(index))
        {
            return false;
        }
        m_Points.RemoveAtKeepOrder(index);
        UpdateSpline();
        return true;
    }

    bool Spline::SetTangent(int32 index, bool incoming, const Float3& tangent)
    {
        if (!m_Points.IsValidIndex(index))
        {
            return false;
        }
        SplinePoint point = m_Points[index];
        if (point.Type != SplinePointType::Free)
        {
            point.Type = SplinePointType::Aligned;
            const Float3 direction = tangent.GetNormalized();
            if (direction.LengthSquared() > 0.0f)
            {
                if (incoming)
                {
                    point.TangentOut = direction * point.TangentOut.Length();
                }
                else
                {
                    point.TangentIn = direction * point.TangentIn.Length();
                }
            }
        }
        if (incoming)
        {
            point.TangentIn = tangent;
        }
        else
        {
            point.TangentOut = tangent;
        }
        return SetPoint(index, point);
    }

    void Spline::UpdateSpline()
    {
        const int32 count = m_Points.Count();
        for (int32 i = 0; i < count; i++)
        {
            SplinePoint& point = m_Points[i];
            if (point.Type == SplinePointType::Free)
            {
                continue;
            }
            if (point.Type == SplinePointType::Aligned)
            {
                if (point.TangentOut.LengthSquared() > 0.0f && Float3::Dot(point.TangentIn.GetNormalized(), point.TangentOut.GetNormalized()) < 0.999999f)
                {
                    point.TangentIn = point.TangentOut.GetNormalized() * point.TangentIn.Length();
                }
                continue;
            }

            const Float3 position = point.LocalTransform.Translation;
            Float3 before = position - m_Points[(i + count - 1) % count].LocalTransform.Translation;
            Float3 after = m_Points[(i + 1) % count].LocalTransform.Translation - position;
            if (!m_ClosedLoop && i == 0)
            {
                before = after;
            }
            if (!m_ClosedLoop && i == count - 1)
            {
                after = before;
            }
            if (point.Type == SplinePointType::Linear)
            {
                // A linear key controls its outgoing segment. The incoming curve ends at the corner.
                point.TangentIn = Float3::Zero;
                point.TangentOut = after;
                continue;
            }

            Float3 tangent = (before + after) * 0.5f;
            if (point.Type == SplinePointType::AutoClamped)
            {
                // A component-wise harmonic mean preserves monotonicity through uneven intervals.
                for (int32 axis = 0; axis < 3; axis++)
                {
                    const float a = before.Raw[axis];
                    const float b = after.Raw[axis];
                    tangent.Raw[axis] = 0.0f;
                    if (a * b > 0.0f)
                    {
                        tangent.Raw[axis] = 2.0f * a * b / (a + b);
                    }
                }
            }
            point.TangentIn = tangent;
            point.TangentOut = tangent;
        }
        UpdateSamples();
    }

    void Spline::OnTransformChanged()
    {
        Actor::OnTransformChanged();
        UpdateSamples();
    }

    void Spline::UpdateSamples()
    {
        const int32 segments = GetSegmentCount();
        const int32 steps = segments * StepsPerSegment;
        m_Samples.Resize(steps + 1);
        m_Distances.Resize(steps + 1);
        m_Samples[0] = GetPositionAtKey(0.0f);
        m_Distances[0] = 0.0f;
        m_Box = BoundingBox(m_Samples[0]);
        for (int32 i = 0; i < segments; i++)
        {
            const SplinePoint& a = m_Points[i];
            const SplinePoint& b = m_Points[(i + 1) % m_Points.Count()];
            // The equivalent Bezier hull bounds the whole cubic, even between samples.
            m_Box.Merge(m_Transform.LocalToWorld(b.LocalTransform.Translation));
            if (a.Type != SplinePointType::Linear)
            {
                m_Box.Merge(m_Transform.LocalToWorld(a.LocalTransform.Translation + a.TangentOut / 3.0f));
                m_Box.Merge(m_Transform.LocalToWorld(b.LocalTransform.Translation - b.TangentIn / 3.0f));
            }
            for (int32 j = 1; j <= StepsPerSegment; j++)
            {
                const int32 sample = i * StepsPerSegment + j;
                m_Samples[sample] = GetPositionAtKey((float)sample / StepsPerSegment);
                m_Distances[sample] = m_Distances[sample - 1] + Float3::Distance(m_Samples[sample - 1], m_Samples[sample]);
            }
        }
        BoundingSphere::FromBox(m_Box, m_Sphere);
        SplineUpdated(this);
    }

    float Spline::GetLength() const
    {
        return m_Distances.Last();
    }

    float Spline::GetSegmentLength(int32 index) const
    {
        if (index < 0 || index >= GetSegmentCount())
        {
            return 0.0f;
        }
        return m_Distances[(index + 1) * StepsPerSegment] - m_Distances[index * StepsPerSegment];
    }

    float Spline::GetDistanceAtPoint(int32 index) const
    {
        if (!m_Points.IsValidIndex(index))
        {
            return 0.0f;
        }
        return m_Distances[index * StepsPerSegment];
    }

    float Spline::GetKeyAtDistance(float distance) const
    {
        const float length = GetLength();
        if (length <= 0.0f)
        {
            return 0.0f;
        }
        if (m_ClosedLoop)
        {
            distance -= Math::Floor(distance / length) * length;
        }
        if (distance <= 0.0f)
        {
            return 0.0f;
        }
        if (distance >= length)
        {
            return (float)GetSegmentCount();
        }

        int32 low = 0;
        int32 high = m_Distances.Count() - 1;
        while (high - low > 1)
        {
            const int32 mid = (low + high) / 2;
            if (m_Distances[mid] < distance)
            {
                low = mid;
            }
            else
            {
                high = mid;
            }
        }
        const float t = (distance - m_Distances[low]) / (m_Distances[high] - m_Distances[low]);
        return (low + t) / StepsPerSegment;
    }

    int32 Spline::ResolveKey(float& key) const
    {
        const int32 count = GetSegmentCount();
        if (m_ClosedLoop)
        {
            key -= Math::Floor(key / count) * count;
        }
        key = Math::Clamp(key, 0.0f, (float)count);
        const int32 index = Math::Min((int32)key, count - 1);
        key -= index;
        return index;
    }

    Float3 Spline::GetPositionAtKey(float key, bool worldSpace) const
    {
        Float3 position = Float3::Zero;
        if (GetSegmentCount() > 0)
        {
            const int32 index = ResolveKey(key);
            const SplinePoint& a = m_Points[index];
            const SplinePoint& b = m_Points[(index + 1) % m_Points.Count()];
            if (a.Type == SplinePointType::Linear)
            {
                position = Float3::Lerp(a.LocalTransform.Translation, b.LocalTransform.Translation, key);
            }
            else
            {
                Float3::Hermite(a.LocalTransform.Translation, a.TangentOut, b.LocalTransform.Translation, b.TangentIn, key, position);
            }
        }
        else if (m_Points.HasItems())
        {
            position = m_Points[0].LocalTransform.Translation;
        }
        if (worldSpace)
        {
            return m_Transform.LocalToWorld(position);
        }
        return position;
    }

    Float3 Spline::GetTangentAtKey(float key, bool worldSpace) const
    {
        if (GetSegmentCount() == 0)
        {
            return Float3::Zero;
        }
        const int32 index = ResolveKey(key);
        const SplinePoint& a = m_Points[index];
        const SplinePoint& b = m_Points[(index + 1) % m_Points.Count()];
        Float3 tangent = b.LocalTransform.Translation - a.LocalTransform.Translation;
        if (a.Type != SplinePointType::Linear)
        {
            tangent = tangent * (6.0f * key * (1.0f - key)) + a.TangentOut * ((3.0f * key - 4.0f) * key + 1.0f) + b.TangentIn * ((3.0f * key - 2.0f) * key);
        }
        if (worldSpace)
        {
            return m_Transform.LocalToWorldVector(tangent);
        }
        return tangent;
    }

    Float3 Spline::GetDirectionAtKey(float key, bool worldSpace) const
    {
        Float3 tangent = GetTangentAtKey(key, worldSpace);
        if (tangent.LengthSquared() < 1e-12f)
        {
            tangent = GetPositionAtKey(key + 0.001f, worldSpace) - GetPositionAtKey(key, worldSpace);
            if (tangent.LengthSquared() < 1e-12f)
            {
                tangent = GetPositionAtKey(key, worldSpace) - GetPositionAtKey(key - 0.001f, worldSpace);
            }
        }
        return tangent.GetNormalized();
    }

    Transform Spline::GetTransformAtKey(float key, bool worldSpace) const
    {
        Transform result = Transform::Identity;
        if (GetSegmentCount() > 0)
        {
            float t = key;
            const int32 index = ResolveKey(t);
            const Transform& a = m_Points[index].LocalTransform;
            const Transform& b = m_Points[(index + 1) % m_Points.Count()].LocalTransform;
            result.Translation = GetPositionAtKey(key, false);
            result.Scale = Float3::Lerp(a.Scale, b.Scale, t);
            Quaternion::Slerp(a.Orientation, b.Orientation, t, result.Orientation);
        }
        else if (m_Points.HasItems())
        {
            result = m_Points[0].LocalTransform;
        }
        if (worldSpace)
        {
            result = m_Transform.LocalToWorld(result);
        }

        const Float3 forward = GetDirectionAtKey(key, worldSpace);
        if (forward.LengthSquared() > 0.0f)
        {
            Float3 up = result.GetUp();
            if (Math::Abs(Float3::Dot(up, forward)) > 0.9999f)
            {
                up = Float3::Cross(forward, result.GetRight());
            }
            result.Orientation = Quaternion::LookRotation(forward, up);
        }
        return result;
    }

    Float3 Spline::GetPositionAtDistance(float distance, bool worldSpace) const
    {
        return GetPositionAtKey(GetKeyAtDistance(distance), worldSpace);
    }

    Float3 Spline::GetTangentAtDistance(float distance, bool worldSpace) const
    {
        return GetTangentAtKey(GetKeyAtDistance(distance), worldSpace);
    }

    Float3 Spline::GetDirectionAtDistance(float distance, bool worldSpace) const
    {
        return GetDirectionAtKey(GetKeyAtDistance(distance), worldSpace);
    }

    Transform Spline::GetTransformAtDistance(float distance, bool worldSpace) const
    {
        return GetTransformAtKey(GetKeyAtDistance(distance), worldSpace);
    }

    float Spline::GetClosestKey(const Float3& worldPosition) const
    {
        float bestKey = 0.0f;
        float bestDistance = (m_Samples[0] - worldPosition).LengthSquared();
        for (int32 i = 1; i < m_Samples.Count(); i++)
        {
            const Float3 start = m_Samples[i - 1];
            const Float3 edge = m_Samples[i] - start;
            const float lengthSquared = edge.LengthSquared();
            if (lengthSquared <= 0.0f)
            {
                continue;
            }
            const float t = Math::Clamp(Float3::Dot(worldPosition - start, edge) / lengthSquared, 0.0f, 1.0f);
            const float key = (i - 1 + t) / StepsPerSegment;
            const float distance = (GetPositionAtKey(key) - worldPosition).LengthSquared();
            if (distance < bestDistance)
            {
                bestDistance = distance;
                bestKey = key;
            }
        }

        // Refine on the analytic curve in world space, including non-uniform actor scale.
        float step = 1.0f / StepsPerSegment;
        for (int32 i = 0; i < 16; i++)
        {
            const float center = bestKey;
            for (int32 side = -1; side <= 1; side += 2)
            {
                const float key = Math::Clamp(center + side * step, 0.0f, (float)GetSegmentCount());
                const float distance = (GetPositionAtKey(key) - worldPosition).LengthSquared();
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    bestKey = key;
                }
            }
            step *= 0.5f;
        }
        return bestKey;
    }

    Float3 Spline::GetClosestPoint(const Float3& worldPosition) const
    {
        return GetPositionAtKey(GetClosestKey(worldPosition));
    }

    int32 Spline::SplitSegment(float key)
    {
        if (key <= 0.0f || key >= GetSegmentCount())
        {
            return -1;
        }
        const int32 index = (int32)key;
        const float t = key - index;
        if (t == 0.0f)
        {
            return -1;
        }
        SplinePoint& a = m_Points[index];
        SplinePoint& b = m_Points[(index + 1) % m_Points.Count()];
        SplinePoint point;
        point.LocalTransform.Translation = GetPositionAtKey(key, false);
        point.LocalTransform.Scale = Float3::Lerp(a.LocalTransform.Scale, b.LocalTransform.Scale, t);
        Quaternion::Slerp(a.LocalTransform.Orientation, b.LocalTransform.Orientation, t, point.LocalTransform.Orientation);

        // Keep the old end derivatives on adjacent segments. Each new unit interval
        // scales the original derivative by its fraction of the original interval.
        const Float3 tangent = GetTangentAtKey(key, false);
        if (b.Type == SplinePointType::Auto || b.Type == SplinePointType::AutoClamped)
        {
            b.Type = SplinePointType::Aligned;
        }
        if (a.Type == SplinePointType::Linear)
        {
            point.Type = SplinePointType::Linear;
        }
        else
        {
            if (a.Type == SplinePointType::Auto || a.Type == SplinePointType::AutoClamped)
            {
                a.Type = SplinePointType::Aligned;
            }
            a.TangentOut *= t;
            b.TangentIn *= 1.0f - t;
            point.Type = SplinePointType::Aligned;
            point.TangentIn = tangent * t;
            point.TangentOut = tangent * (1.0f - t);
        }
        m_Points.Insert(index + 1, point);
        UpdateSpline();
        return index + 1;
    }

#if SE_EDITOR
    void Spline::OnDebugDraw(ActorDebugDraw& draw) const
    {
        Float4 color(0.35f, 0.75f, 0.95f, 0.85f);
        float width = 1.5f;
        if (draw.Selected)
        {
            color = Float4(1.0f, 0.7f, 0.18f, 1.0f);
            width = 2.5f;
        }
        for (int32 i = 1; i < m_Samples.Count(); i++)
        {
            draw.Line(m_Samples[i - 1], m_Samples[i], color, width);
        }
        if (!draw.Selected && GetLength() == 0.0f)
        {
            draw.Point(m_Samples[0], color);
        }
    }

    void Spline::OnDebugDrawSelected(ActorDebugDraw& draw) const
    {
        if (m_Points.IsEmpty())
        {
            draw.Point(GetPosition(), Float4(1.0f, 0.7f, 0.18f, 1.0f));
            return;
        }
        const Float4 handleColor(0.25f, 0.95f, 0.75f, 1.0f);
        for (int32 i = 0; i < m_Points.Count(); i++)
        {
            const SplinePoint& point = m_Points[i];
            const Float3 center = m_Transform.LocalToWorld(point.LocalTransform.Translation);
            if (!draw.Selection->Contains(i))
            {
                draw.Point(center, Float4(0.8f, 0.9f, 1.0f, 1.0f));
                continue;
            }

            if (point.Type != SplinePointType::Linear && GetSegmentCount() > 0)
            {
                const int32 previous = (i + m_Points.Count() - 1) % m_Points.Count();
                if ((m_ClosedLoop || i > 0) && m_Points[previous].Type != SplinePointType::Linear)
                {
                    const Float3 handle = center - m_Transform.LocalToWorldVector(point.TangentIn) / 3.0f;
                    draw.Line(center, handle, handleColor);
                    draw.Point(handle, handleColor);
                }
                if (m_ClosedLoop || i < m_Points.Count() - 1)
                {
                    const Float3 handle = center + m_Transform.LocalToWorldVector(point.TangentOut) / 3.0f;
                    draw.Line(center, handle, handleColor);
                    draw.Point(handle, handleColor);
                }
            }
            draw.Point(center, Float4(1.0f, 0.45f, 0.05f, 1.0f));
        }
    }
#endif

    void Spline::Serialize(SerializeContext& context)
    {
        Actor::Serialize(context);
        SERIALIZE_GET_OTHER_OBJ(Spline, context.otherObj);
        SERIALIZE_MEMBER(ClosedLoop, m_ClosedLoop);
        if (!other || m_Points != other->m_Points)
        {
            context.stream.JKEY("Points");
            context.stream.StartArray();
            for (const SplinePoint& point : m_Points)
            {
                context.stream.StartObject();
                context.stream.JKEY("Transform");
                context.stream.Transform(point.LocalTransform);
                context.stream.JKEY("TangentIn");
                context.stream.Float3(point.TangentIn);
                context.stream.JKEY("TangentOut");
                context.stream.Float3(point.TangentOut);
                context.stream.JKEY("Type");
                context.stream.Int((int32)point.Type);
                context.stream.EndObject();
            }
            context.stream.EndArray();
        }
    }

    void Spline::Deserialize(DeserializeContext& context)
    {
        Actor::Deserialize(context);
        DESERIALIZE_MEMBER(ClosedLoop, m_ClosedLoop);
        const auto entries = SERIALIZE_FIND_MEMBER(context.stream, "Points");
        if (entries != context.stream->MemberEnd() && entries->value.IsArray())
        {
            m_Points.Clear();
            for (const auto& entry : entries->value.GetArray())
            {
                DeserializeContext::StreamScope scope(context, entry);
                SplinePoint point;
                DESERIALIZE_MEMBER(Transform, point.LocalTransform);
                DESERIALIZE_MEMBER(TangentIn, point.TangentIn);
                DESERIALIZE_MEMBER(TangentOut, point.TangentOut);
                DESERIALIZE_MEMBER(Type, point.Type);
                m_Points.Add(point);
            }
        }
        UpdateSpline();
    }
} // namespace SE
