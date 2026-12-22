#include "cgl/collision/BoxTests.h"

namespace cgl::collision
{

static constexpr float kParallel = 0.00001f;  // 0x140AC7314
static constexpr float kTouching = 0.0001f;   // 0x140D4F01C: what is nearer counts as touched
static constexpr float kOpposite = -0.99999f; // 0x140AC7A98
static constexpr float kNearlyX = 0.99999f;   // 0x140095CF0
static constexpr float kHalf = 0.5f;
static constexpr CQuaternion kHalfTurn = { 0.0f, 1.0f, 0.0f, 0.0f }; // 0x14130D9D8: from x to -x

static constexpr uint32_t kX = 1;
static constexpr uint32_t kY = 2;
static constexpr uint32_t kZ = 4;

/** @brief One axis of ClipToBox. */
struct AxisClip
{
    float m_Near;
    float m_Far;
    bool m_bBackwards;
};

static AxisClip ClipAxis(float Origin, float Direction, float HalfSize, bool IsParallel) noexcept
{
    const float Factor = Direction == 0.0f ? 0.0f : 1.0f / Direction;
    const float ToLow = (-HalfSize - Origin) * Factor;
    const float ToHigh = (HalfSize - Origin) * Factor;
    const bool IsBackwards = ToLow > ToHigh;

    if (IsParallel)
    {
        return { -FLT_MAX, FLT_MAX, IsBackwards };
    }

    return { IsBackwards ? ToHigh : ToLow, IsBackwards ? ToLow : ToHigh, IsBackwards };
}

bool ClipToBox(const CVector& Origin, const CVector& Direction, float Length, const CVector& HalfSize, float Parallel,
               BoxClip& Clip) noexcept
{
    const bool ParallelX = Parallel > fabsf(Direction.m_X);
    const bool ParallelY = Parallel > fabsf(Direction.m_Y);
    const bool ParallelZ = Parallel > fabsf(Direction.m_Z);

    if ((ParallelX && fabsf(Origin.m_X) > HalfSize.m_X) || (ParallelY && fabsf(Origin.m_Y) > HalfSize.m_Y) ||
        (ParallelZ && fabsf(Origin.m_Z) > HalfSize.m_Z))
    {
        return false;
    }

    const AxisClip X = ClipAxis(Origin.m_X, Direction.m_X, HalfSize.m_X, ParallelX);
    const AxisClip Y = ClipAxis(Origin.m_Y, Direction.m_Y, HalfSize.m_Y, ParallelY);
    const AxisClip Z = ClipAxis(Origin.m_Z, Direction.m_Z, HalfSize.m_Z, ParallelZ);

    if (X.m_Near > Length || Y.m_Near > Length || Z.m_Near > Length || 0.0f > X.m_Far || 0.0f > Y.m_Far || 0.0f > Z.m_Far)
    {
        return false;
    }

    Clip.m_Near = Larger(Larger(X.m_Near, Y.m_Near), Z.m_Near);
    Clip.m_Far = Smaller(Smaller(X.m_Far, Y.m_Far), Z.m_Far);
    Clip.m_NearByAxis = { X.m_Near, Y.m_Near, Z.m_Near };
    Clip.m_Backwards = (X.m_bBackwards ? kX : 0) | (Y.m_bBackwards ? kY : 0) | (Z.m_bBackwards ? kZ : 0);

    return !(Clip.m_Near > Clip.m_Far);
}

bool CrossBox(const Segment& Ray, const TurnedBox& Box, float& Distance, CVector& Normal) noexcept
{
    const CQuaternion Back = Invert(Box.m_Rotation);
    BoxClip Clip;

    if (!ClipToBox(Turn(Back, Ray.m_Origin - Box.m_Center), Turn(Back, Ray.m_Direction), Ray.m_Length, Box.m_HalfSize, kParallel, Clip))
    {
        return false;
    }

    const CVector& Axis = Clip.m_Near == Clip.m_NearByAxis.m_X ? kAxisX : Clip.m_Near == Clip.m_NearByAxis.m_Y ? kAxisY : kAxisZ;

    Distance = Clip.m_Near;
    Normal =
        Turn(Box.m_Rotation, { (Clip.m_Backwards & kX) != 0 ? Axis.m_X : -Axis.m_X, (Clip.m_Backwards & kY) != 0 ? Axis.m_Y : -Axis.m_Y,
                               (Clip.m_Backwards & kZ) != 0 ? Axis.m_Z : -Axis.m_Z });

    return true;
}

CQuaternion MakeTurnFromX(const CVector& Direction) noexcept
{
    if (fabsf(Direction.m_X) > kNearlyX)
    {
        return Direction.m_X <= 0.0f ? kHalfTurn : CQuaternion{};
    }

    const float Squared = Direction.m_X + Direction.m_X + 2.0f;
    const float Factor = 1.0f / sqrtf(Squared);

    return { 0.0f, -(Factor * Direction.m_Z), Factor * Direction.m_Y, Squared * kHalf * Factor };
}

/** @brief Whether a distance along a segment is neither before its start nor after its end. */
static bool IsOnSegment(float Distance, float Length) noexcept { return Distance == Clamp(Distance, 0.0f, Length); }

bool CrossCapsule(const Segment& Ray, const TurnedCapsule& Capsule, float& Distance, CVector& AxisPoint) noexcept
{
    const CQuaternion Back = Invert(Capsule.m_Rotation);
    const CVector Origin = Turn(Back, Ray.m_Origin - Capsule.m_Start);
    const CVector Direction = Turn(Back, Ray.m_Direction);
    const float SquaredRadius = Capsule.m_Radius * Capsule.m_Radius;
    const float A = Direction.m_Y * Direction.m_Y + 0.0f + Direction.m_Z * Direction.m_Z;
    const float C = Origin.m_Y * Origin.m_Y + 0.0f + Origin.m_Z * Origin.m_Z - SquaredRadius;
    CVector OnAxis;
    float Along;

    if (kParallel > A)
    {
        // Along the capsule: it can only enter through one of the round ends.
        if (C > 0.0f)
        {
            return false;
        }

        const float Depth = sqrtf(-C);

        if (0.0f > Direction.m_X)
        {
            OnAxis.m_X = Capsule.m_Length;
            Along = Origin.m_X - Capsule.m_Length - Depth;
        }
        else
        {
            Along = -Depth - Origin.m_X;
        }
    }
    else
    {
        const float B = Origin.m_Y * Direction.m_Y + 0.0f + Origin.m_Z * Direction.m_Z;
        const float Discriminant = B * B - C * A;

        if (0.0f > Discriminant)
        {
            return false;
        }

        Along = (-B - sqrtf(Discriminant)) * (1.0f / A);

        const float X = Direction.m_X * Along + Origin.m_X;
        OnAxis.m_X = Clamp(X, 0.0f, Capsule.m_Length);

        if (X != OnAxis.m_X)
        {
            const float Nearest = Dot(OnAxis - Origin, Direction);
            const float Squared = LengthSquared(OnAxis - (Direction * Nearest + Origin));

            if (Squared > SquaredRadius)
            {
                return false;
            }

            Along = Nearest - sqrtf(SquaredRadius - Squared);
        }
    }

    if (!IsOnSegment(Along, Ray.m_Length))
    {
        return false;
    }

    Distance = Along;
    AxisPoint = Capsule.m_Start + Turn(Capsule.m_Rotation, OnAxis);

    return true;
}

float FindNearestOnBox(const CVector& Point, const CVector& HalfSize, SurfacePoint& Surface) noexcept
{
    const CVector Low = HalfSize * -1.0f;
    const CVector Inside = Smaller(Larger(Point, Low), HalfSize);
    const CVector Offset = Point - Inside;
    const float Squared = LengthSquared(Offset);

    if (Squared > 0.0f)
    {
        const float Distance = sqrtf(Squared);

        Surface = { Inside, Offset * (1.0f / Distance) };

        return Distance;
    }

    const CVector Depth = HalfSize - Absolute(Inside);
    const float Least = Smaller(Smaller(Depth.m_X, Depth.m_Y), Depth.m_Z);
    const uint32_t Kept = Depth.m_X == Least ? kZ : Depth.m_Y == Least ? kY : kX;
    const CVector Side = { 0.0f > Inside.m_X ? 1.0f : -1.0f, 0.0f > Inside.m_Y ? 1.0f : -1.0f, 0.0f > Inside.m_Z ? 1.0f : -1.0f };

    Surface.m_Point = { Kept == kX ? Inside.m_X : HalfSize.m_X * Side.m_X, Kept == kY ? Inside.m_Y : HalfSize.m_Y * Side.m_Y,
                        Kept == kZ ? Inside.m_Z : HalfSize.m_Z * Side.m_Z };
    Surface.m_Normal = { Kept == kX ? 0.0f : Side.m_X, Kept == kY ? 0.0f : Side.m_Y, Kept == kZ ? 0.0f : Side.m_Z };

    return -Least;
}

CVector MakeSquareTo(const CVector& Direction) noexcept
{
    const float OffX = Direction.m_Y * Direction.m_Y + 0.0f + Direction.m_Z * Direction.m_Z;

    return Cross(Direction, OffX > 0.0f ? kAxisX : kAxisY);
}

/** @brief Each part of the way from From to To, times how much of a normal lies along that axis. */
static CVector MoveAlongNormal(const CVector& From, const CVector& To, const CVector& Normal) noexcept
{
    const CVector Way = To - From;

    return { fabsf(Normal.m_X) * Way.m_X + From.m_X, fabsf(Normal.m_Y) * Way.m_Y + From.m_Y, fabsf(Normal.m_Z) * Way.m_Z + From.m_Z };
}

bool TouchBox(const Capsule& Moved, const TurnedBox& Box, SurfacePoint& Surface, float& Along, float& Distance) noexcept
{
    const CQuaternion Back = Invert(Box.m_Rotation);
    const Segment Line = { Turn(Back, Moved.m_Origin - Box.m_Center), Turn(Back, Moved.m_Direction), Moved.m_Length };
    const float Middle = Line.m_Length * kHalf;
    SurfacePoint AtMiddle;
    const float FromMiddle = FindNearestOnBox(Line.m_Direction * Middle + Line.m_Origin, Box.m_HalfSize, AtMiddle);

    if (FromMiddle > Moved.m_Radius + Middle)
    {
        return false;
    }

    const auto ToWorld = [&Box](const SurfacePoint& Local) -> SurfacePoint
    { return { Box.m_Center + Turn(Box.m_Rotation, Local.m_Point), Turn(Box.m_Rotation, Local.m_Normal) }; };

    const float Leaning = Dot(AtMiddle.m_Normal, Line.m_Direction);

    if (kParallel > fabsf(Leaning))
    {
        if (FromMiddle > Moved.m_Radius)
        {
            return false;
        }

        Surface = ToWorld(AtMiddle);
        Along = Middle;
        Distance = kTouching > FromMiddle ? 0.0f : FromMiddle;

        return true;
    }

    // The end that points at the box, and from what the box looks like from there a better place in between.
    const float End = 0.0f > Leaning ? Line.m_Length : 0.0f;
    SurfacePoint Nearest;
    float FromNearest = FindNearestOnBox(Line.m_Direction * End + Line.m_Origin, Box.m_HalfSize, Nearest);

    if (FromNearest > sqrtf(Moved.m_Radius * Moved.m_Radius + Middle * Middle))
    {
        return false;
    }

    const float SameWay = Dot(AtMiddle.m_Normal, Nearest.m_Normal);
    CVector Between = Nearest.m_Point;
    bool RoundEdge = false;

    if (!(SameWay > 0.0f))
    {
        const CVector FromEnd = MoveAlongNormal(Nearest.m_Point, AtMiddle.m_Point, AtMiddle.m_Normal);

        if (kOpposite > SameWay)
        {
            Between = FromEnd;
        }
        else
        {
            const CVector FromMiddlePoint = MoveAlongNormal(AtMiddle.m_Point, Nearest.m_Point, Nearest.m_Normal);
            const float Share = (1.0f - SameWay) * kHalf;

            Between = FromMiddlePoint * (1.0f - Share) + FromEnd * Share;
            RoundEdge = true;
        }
    }

    const float Place = Clamp(Dot(Between - Line.m_Origin, Line.m_Direction), 0.0f, Line.m_Length);
    const CVector OnLine = Line.m_Direction * Place + Line.m_Origin;

    if (fabsf(Place - End) > kParallel)
    {
        FromNearest = FindNearestOnBox(OnLine, Box.m_HalfSize, Nearest);
    }

    if (FromNearest > Moved.m_Radius)
    {
        return false;
    }

    if (RoundEdge && kParallel > FromNearest)
    {
        CVector Way = Between - OnLine;
        const float Squared = LengthSquared(Way);

        FromNearest = -sqrtf(Squared);

        if (!(Squared > 0.0f))
        {
            Way = MakeSquareTo(Line.m_Direction);
        }

        Nearest = { Between, Way * (1.0f / sqrtf(LengthSquared(Way))) };
    }

    Surface = ToWorld(Nearest);
    Along = Place;

    const float Facing = Dot(Surface.m_Normal, Moved.m_Direction);
    const float Depth = 0.0f > Facing ? (Line.m_Length - Place) * Facing + FromNearest : FromNearest - Facing * Place;

    Distance = kTouching > Depth ? 0.0f : Depth;

    return true;
}

} // namespace cgl::collision
