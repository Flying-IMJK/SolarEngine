#pragma once

#include <Runtime/Core/Types/Delegate.h>
#include <Runtime/Level/Actor.h>

namespace SE
{
    SE_ENUM(Reflect, API())
    enum class SplinePointType
    {
        Linear,
        Auto,
        AutoClamped,
        Aligned,
        Free
    };

    /// Local control data. Both tangents are derivatives in the direction of increasing key.
    SE_STRUCT(API())
    struct SE_API_RUNTIME SplinePoint
    {
        SCRIPTING_TYPE_MIN(SplinePoint)

    public:
        SE_FIELD(API())
        Transform LocalTransform = Transform::Identity;

        SE_FIELD(API())
        Float3 TangentIn = Float3::Zero;

        SE_FIELD(API())
        Float3 TangentOut = Float3::Zero;

        SE_FIELD(API())
        SplinePointType Type = SplinePointType::Auto;

        bool operator==(const SplinePoint& other) const;
        bool operator!=(const SplinePoint& other) const { return !(*this == other); }
    };

    /// Piecewise cubic Hermite path. Integer keys address control points, distances use world units.
    SE_CLASS(Reflect, API(Attributes = "CreateMenus(\"Spline\")"))
    class SE_API_RUNTIME Spline : public Actor
    {
        SCRIPTING_TYPE(Spline);
        SE_DEFINE_CLASS(Spline, Actor);

    public:
        SE_FUNCTION(API(Prop, Attributes = "EditorDisplay(\"Spline\")"))
        bool GetClosedLoop() const { return m_ClosedLoop; }

        SE_FUNCTION(API(Prop))
        void SetClosedLoop(bool value);

        /// Read a snapshot in managed code. Assign it back to apply a batch in one update.
        SE_FUNCTION(API(Prop, Attributes = "HideInEditor"))
        const List<SplinePoint>& GetPoints() const { return m_Points; }

        SE_FUNCTION(API(Prop))
        void SetPoints(const List<SplinePoint>& value);

        SE_FUNCTION(API(Prop, Attributes = "EditorDisplay(\"Spline\")"))
        int32 GetPointsCount() const { return m_Points.Count(); }

        SE_FUNCTION(API(Prop, Attributes = "HideInEditor"))
        int32 GetSegmentCount() const;

        SE_FUNCTION(API(Prop, Attributes = "EditorDisplay(\"Spline\")"))
        float GetLength() const;

        /// Raised after control data or the actor transform changes and the cache is current.
        SE_EVENT(API())
        Delegate<Spline*> SplineUpdated;

        SE_FUNCTION(API())
        void AddPoint(const SplinePoint& point);

        SE_FUNCTION(API())
        bool InsertPoint(int32 index, const SplinePoint& point);

        SE_FUNCTION(API())
        bool SetPoint(int32 index, const SplinePoint& point);

        SE_FUNCTION(API())
        bool RemovePoint(int32 index);

        /// Split inside a segment without moving the path. Returns the new index or -1 at an endpoint.
        SE_FUNCTION(API())
        int32 SplitSegment(float key);

        /// Dragging an automatic handle converts it to aligned manual tangents.
        SE_FUNCTION(API())
        bool SetTangent(int32 index, bool incoming, const Float3& tangent);

        SE_FUNCTION(API())
        float GetSegmentLength(int32 index) const;

        SE_FUNCTION(API())
        float GetDistanceAtPoint(int32 index) const;

        SE_FUNCTION(API())
        float GetKeyAtDistance(float distance) const;

        SE_FUNCTION(API())
        Float3 GetPositionAtKey(float key, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Float3 GetTangentAtKey(float key, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Float3 GetDirectionAtKey(float key, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Transform GetTransformAtKey(float key, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Float3 GetPositionAtDistance(float distance, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Float3 GetTangentAtDistance(float distance, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Float3 GetDirectionAtDistance(float distance, bool worldSpace = true) const;

        SE_FUNCTION(API())
        Transform GetTransformAtDistance(float distance, bool worldSpace = true) const;

        SE_FUNCTION(API())
        float GetClosestKey(const Float3& worldPosition) const;

        SE_FUNCTION(API())
        Float3 GetClosestPoint(const Float3& worldPosition) const;

        /// World polyline shared by editor drawing and screen-space picking.
        SE_FUNCTION(API())
        const List<Float3>& GetSamples() const { return m_Samples; }

#if SE_EDITOR
        void OnDebugDraw(ActorDebugDraw& draw) const override;
        void OnDebugDrawSelected(ActorDebugDraw& draw) const override;
#endif
        void Serialize(SerializeContext& context) override;
        void Deserialize(DeserializeContext& context) override;

    protected:
        void OnTransformChanged() override;

    private:
        static constexpr int32 StepsPerSegment = 32;
        bool m_ClosedLoop = false;
        List<SplinePoint> m_Points;
        List<Float3> m_Samples;
        List<float> m_Distances;

        void UpdateSpline();
        void UpdateSamples();
        int32 ResolveKey(float& key) const;
    };
} // namespace SE
