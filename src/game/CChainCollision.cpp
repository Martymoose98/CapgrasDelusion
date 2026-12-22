#include "game/CChainCollision.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "game/CModelMotionManager.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kNearlyNothing = 0.000001f;   // the tolerance of Wild Magic's tests, which the game's collision library is made of
static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f }; // 0x140D4F0E0

/** @brief Up to two places along a line. */
struct Crossings
{
    void Add(float Place) noexcept { m_Places[m_Count++] = Place; }

    int32_t m_Count = 0;
    float m_Places[2] = {};
};

/** @brief Part of a line, seen from its middle. 0x1400A0730 (read). */
struct CenteredSegment
{
    CenteredSegment(const CVector& From, const CVector& To) noexcept : m_Center((To + From) * 0.5f), m_Direction(To - From)
    {
        if (tp::K_MATH::Dot(m_Direction, m_Direction) > 0.0f)
        {
            m_Direction = tp::K_MATH::Normalize(m_Direction);
            m_Extent = tp::K_MATH::Dot(To - m_Center, m_Direction);
        }
        else
        {
            m_Direction = { 0.0f, 0.0f, 1.0f };
        }
    }

    CVector m_Center;
    CVector m_Direction;
    float m_Extent = 0.0f;
};

/**
 * @brief Of the places where the segment's line goes through a shape, that on the segment which is nearest to its start. False without one.
 * The ends of 0x1403512A0, 0x140351010 and 0x1403514C0 (read).
 */
static bool FindEntry(const CenteredSegment& Segment, const CVector& From, const Crossings& Line, CVector& Entry) noexcept
{
    float Nearest = FLT_MAX;

    for (int32_t Index = 0; Index < Line.m_Count; ++Index)
    {
        const float Place = Line.m_Places[Index];

        if (-Segment.m_Extent > Place || Place > Segment.m_Extent)
        {
            continue;
        }

        const CVector Point = Segment.m_Direction * Place + Segment.m_Center;
        const float Distance = tp::K_MATH::GetLength(Point - From);

        if (Distance < Nearest)
        {
            Nearest = Distance;
            Entry = Point;
        }
    }

    return Nearest < FLT_MAX;
}

/** @brief A line and a sphere. The start of 0x1400A4780 (read). */
static Crossings CrossSphere(const CenteredSegment& Line, const CVector& Center, float Radius) noexcept
{
    const CVector Way = Center - Line.m_Center;
    const float Middle = tp::K_MATH::Dot(Way, Line.m_Direction);
    const float Square = (Middle * Middle + Radius * Radius) - tp::K_MATH::Dot(Way, Way);
    Crossings Found;

    if (Square >= kNearlyNothing)
    {
        const float Half = sqrtf(Square);
        Found.Add(Middle - Half);
        Found.Add(Half + Middle);
    }
    else if (Square >= 0.0f)
    {
        Found.Add(Middle);
    }

    return Found;
}

/** @brief A line and a box, by clipping it at each of the six sides. 0x1400A3060 (read). */
static Crossings CrossBox(const CenteredSegment& Line, const CMatrix& Box, const CVector& HalfSize) noexcept
{
    static constexpr int32_t kAxisCount = 3;

    const CVector Way = Line.m_Center - Box.GetColumn(tp::K_MATH::kTranslationColumn);
    const float Sizes[kAxisCount] = { HalfSize.m_X, HalfSize.m_Y, HalfSize.m_Z };
    float Begin = -FLT_MAX;
    float End = FLT_MAX;

    const auto Clip = [&Begin, &End](float Slope, float Height)
    {
        if (Slope > 0.0f)
        {
            if (Height > Slope * End)
            {
                return false;
            }

            Begin = Height > Slope * Begin ? Height / Slope : Begin;

            return true;
        }

        if (Slope < 0.0f)
        {
            if (Height > Slope * Begin)
            {
                return false;
            }

            End = Height > Slope * End ? Height / Slope : End;

            return true;
        }

        return Height <= 0.0f;
    };

    for (int32_t Axis = 0; Axis < kAxisCount; ++Axis)
    {
        const CVector Direction = Box.GetColumn(Axis);
        const float Slope = tp::K_MATH::Dot(Line.m_Direction, Direction);
        const float Place = tp::K_MATH::Dot(Direction, Way);

        if (!Clip(Slope, -(Sizes[Axis] + Place)) || !Clip(-Slope, Place - Sizes[Axis]))
        {
            return {};
        }
    }

    Crossings Found;
    Found.Add(Begin);

    if (End > Begin)
    {
        Found.Add(End);
    }

    return Found;
}

/** @brief A line and a capsule: first the tube, then the two half spheres at its ends. 0x1400A3530 (read). */
static Crossings CrossCapsule(const CenteredSegment& Line, const CenteredSegment& Middle, float Radius) noexcept
{
    static constexpr float kParallel = 0.99999899f;

    // Seen from the capsule, whose middle line is the z axis. Retail has a mistake here, which is kept: it multiplies with the matrix out
    // of the capsule's space instead of the one into it, so that a capsule that lies aslant is felt a little beside its place.
    const CVector W = tp::K_MATH::Normalize(tp::K_MATH::Negate(Middle.m_Direction));
    const CVector Other = fabsf(Middle.m_Direction.m_X) <= kNearlyNothing ? CVector{ 1.0f, 0.0f, 0.0f } : kUp;
    const CVector U = tp::K_MATH::Normalize(tp::K_MATH::Cross(Other, W));
    const CVector V = tp::K_MATH::Cross(W, U);
    const CVector Way = Line.m_Center - Middle.m_Center;
    const CVector P = U * Way.m_X + V * Way.m_Y + W * Way.m_Z;
    const CVector D = U * Line.m_Direction.m_X + V * Line.m_Direction.m_Y + W * Line.m_Direction.m_Z;
    const float RadiusSquared = Radius * Radius;
    const float FromAxisSquared = P.m_X * P.m_X + P.m_Y * P.m_Y;
    const float Extent = Middle.m_Extent;
    Crossings Found;

    if (fabsf(D.m_Z) >= kParallel)
    {
        if (RadiusSquared - FromAxisSquared < 0.0f)
        {
            return Found;
        }

        const float Half = sqrtf(RadiusSquared - FromAxisSquared) + Extent;
        const float Place = D.m_Z > 0.0f ? -P.m_Z : P.m_Z;
        Found.Add(Place - Half);
        Found.Add(Half + Place);

        return Found;
    }

    float C = FromAxisSquared - RadiusSquared;
    float B = P.m_X * D.m_X + P.m_Y * D.m_Y;
    const float A = D.m_X * D.m_X + D.m_Y * D.m_Y;
    const float Square = B * B - A * C;

    if (Square < 0.0f)
    {
        return Found;
    }

    if (Square > kNearlyNothing)
    {
        const float Root = sqrtf(Square);

        for (const float Place : { (-B - Root) * (1.0f / A), (Root - B) * (1.0f / A) })
        {
            if (Extent >= fabsf(Place * D.m_Z + P.m_Z))
            {
                Found.Add(Place);
            }
        }

        if (Found.m_Count == 2)
        {
            return Found;
        }
    }
    else if (const float Place = -(B / A); Extent >= fabsf(D.m_Z * Place + P.m_Z))
    {
        Found.Add(Place);

        return Found;
    }

    for (const bool IsUpper : { false, true })
    {
        if (IsUpper)
        {
            C -= Extent * 4.0f * P.m_Z;
            B -= (Extent + Extent) * D.m_Z;
        }
        else
        {
            B += D.m_Z * (P.m_Z + Extent);
            C += (P.m_Z + Extent) * (P.m_Z + Extent);
        }

        const float SphereSquare = B * B - C;

        if (SphereSquare < -kNearlyNothing)
        {
            continue;
        }

        const float Root = SphereSquare > kNearlyNothing ? sqrtf(SphereSquare) : 0.0f;
        const float Places[2] = { -B - Root, Root - B };

        for (int32_t Index = 0; Index < (SphereSquare > kNearlyNothing ? 2 : 1); ++Index)
        {
            const float Height = D.m_Z * Places[Index] + P.m_Z;

            if ((IsUpper ? Height : -Height) >= Extent)
            {
                Found.Add(Places[Index]);

                if (Found.m_Count == 2)
                {
                    return Found;
                }
            }
        }
    }

    return Found;
}

/**
 * @brief Where a link of a length that begins at From can end on a sphere: of the two places in the plane through the sphere's middle, the
 * one nearer to Near. False if everything lies on one line.
 */
static bool FindEndOnSphere(const CVector& From, const CVector& ToCenter, float Distance, float RadiusSquared, float LengthSquared,
                            const CVector& Near, CVector& End) noexcept
{
    const CVector Off = tp::K_MATH::Cross(tp::K_MATH::Cross(Near - From, ToCenter), ToCenter);

    if (!tp::K_MATH::HasLength(Off))
    {
        return false;
    }

    const CVector Side = tp::K_MATH::Normalize(Off);
    const float Along = (LengthSquared - RadiusSquared) / (Distance + Distance) + Distance * 0.5f;
    const float HeightSquared = LengthSquared - Along * Along;
    const float Height = HeightSquared > 0.0f ? sqrtf(HeightSquared) : 0.0f;
    const CVector Base = ToCenter * Along + From;
    const CVector First = Side * Height + Base;
    const CVector Second = Side * -Height + Base;

    End = tp::K_MATH::GetLength(Second - Near) >= tp::K_MATH::GetLength(First - Near) ? First : Second;

    return true;
}

/** @brief A little away from the sphere, and back to the length of the link. */
static CVector LiftOff(const CVector& End, const CVector& Center, float Distance, const CVector& From, float Length) noexcept
{
    const CVector Lifted = tp::K_MATH::Normalize(End - Center) * Distance + End;

    return tp::K_MATH::Normalize(Lifted - From) * Length + From;
}

/** @brief 0x1403FB650 (read), for a sphere and for the ends of a capsule. */
static bool TestSphere(const CVector& Center, float Radius, const CVector& From, float Length, CVector& End, CVector& Normal) noexcept
{
    static constexpr float kGapInside = 0.001f;
    static constexpr float kGapBehind = 0.0001f;
    static constexpr float kInsideStart = 0.01f;

    const CVector Start = End;
    const CVector Way = Center - From;
    const float Distance = tp::K_MATH::GetLength(Way);
    const CVector ToCenter = tp::K_MATH::Normalize(Way);
    const float RadiusSquared = Radius * Radius;

    if (Radius > tp::K_MATH::GetLength(Start - Center))
    {
        if (!FindEndOnSphere(From, ToCenter, Distance, RadiusSquared, Length * Length, Start, End))
        {
            return false;
        }

        End = LiftOff(End, Center, kGapInside, From, Length);
        Normal = tp::K_MATH::Normalize(End - Center);

        return true;
    }

    // Its end is outside, but it may go through.
    const CenteredSegment Link(From, Start);
    CVector Entry;

    if (!FindEntry(Link, From, CrossSphere(Link, Center, Radius), Entry) || Radius - kInsideStart > Distance)
    {
        return false;
    }

    // As long as the link is up to where it would only just touch.
    const float TangentSquared = Distance * Distance - RadiusSquared;
    const float Reach = TangentSquared > 0.0f ? std::min(sqrtf(TangentSquared), Length) : Length;
    CVector Moved;

    if (!FindEndOnSphere(From, ToCenter, Distance, RadiusSquared, Reach * Reach, Entry, Moved))
    {
        return false;
    }

    Moved = LiftOff(Moved, Center, kGapBehind, From, Length);

    if (tp::K_MATH::GetLength(Start - Center) >= tp::K_MATH::GetLength(Moved - Center))
    {
        return false; // no better than before
    }

    End = Moved;
    Normal = tp::K_MATH::Normalize(End - Center);

    return true;
}

/** @brief How far along a direction a point is, added up as in 0x1400A12E0 (read). */
static float GetPlaceAlong(const CVector& Origin, const CVector& Direction, const CVector& Point) noexcept
{
    return tp::K_MATH::Dot(Point - Origin, Direction);
}

/**
 * @brief Lays the end of a link on a line through Entry that runs along the surface. False if the link is too short for that. 0x1403FAE90
 * (read).
 */
static bool LayOnLine(const CVector& From, float Length, const CVector& Entry, const CVector& Line, CVector& End) noexcept
{
    static constexpr float kGap = 0.005f;

    const CVector Foot = Line * GetPlaceAlong(Entry, Line, From) + Entry;
    const CVector Way = Foot - From;
    const CVector Near = tp::K_MATH::Normalize(Way) * std::max(0.0f, tp::K_MATH::GetLength(Way) - kGap) + From;
    const float Distance = tp::K_MATH::GetLength(Near - From);
    const float Square = Length * Length - Distance * Distance;

    if (Square <= 0.0f)
    {
        return false;
    }

    const CVector Rest = Line * sqrtf(Square);
    End = tp::K_MATH::Dot(Entry - From, Line) < 0.0f ? Near - Rest : Rest + Near;

    return true;
}

bool CChainCollisionSphere::Test(const CVector& From, float Length, CVector& End, CVector& Normal) const noexcept
{
    return TestSphere(m_Center, m_Radius, From, Length, End, Normal);
}

bool CChainCollisionCapsule::Test(const CVector& From, float Length, CVector& End, CVector& Normal) const noexcept
{
    static constexpr float kGap = 0.001f;

    if (TestSphere(m_Begin, m_Radius + kGap, From, Length, End, Normal) || TestSphere(m_End, m_Radius + kGap, From, Length, End, Normal))
    {
        return true;
    }

    const CenteredSegment Link(From, End);
    const CVector Way = m_End - m_Begin;
    CVector Entry;

    if (!FindEntry(Link, From, CrossCapsule(Link, CenteredSegment(m_Begin, m_End), m_Radius), Entry) || !tp::K_MATH::HasLength(Way))
    {
        return false;
    }

    const CVector Axis = tp::K_MATH::Normalize(Way);
    const CVector OnAxis = Axis * GetPlaceAlong(m_Begin, Axis, Entry) + m_Begin;

    Normal = tp::K_MATH::Normalize(Entry - OnAxis);

    if (tp::K_MATH::GetLength(Entry - OnAxis) > 0.0f)
    {
        Entry = Normal * (m_Radius + kGap) + OnAxis;
    }

    return LayOnLine(From, Length, Entry, Axis, End);
}

CChainCollisionBox::CChainCollisionBox(const CVector& Side, const CVector& Top, const CVector& Bottom, const CVector& HalfSize) noexcept
    : m_HalfSize(HalfSize)
{
    const CVector Y = tp::K_MATH::Normalize(Top - Bottom);
    const CVector X = tp::K_MATH::Normalize(tp::K_MATH::Cross(Y, Side));

    m_Matrix.SetColumn(0, X);
    m_Matrix.SetColumn(1, Y);
    m_Matrix.SetColumn(2, tp::K_MATH::Normalize(tp::K_MATH::Cross(X, Y)));
    m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, (Top + Bottom) * 0.5f);
}

bool CChainCollisionBox::Test(const CVector& From, float Length, CVector& End, CVector& Normal) const noexcept
{
    static constexpr float kLiesFlat = 0.001f;
    static constexpr float kSurface = 0.001f;
    static constexpr float kPointsUp = 0.99f;

    const CenteredSegment Link(From, End);
    CVector Entry;

    if (!FindEntry(Link, From, CrossBox(Link, m_Matrix, m_HalfSize), Entry))
    {
        return false;
    }

    const CVector X = m_Matrix.GetColumn(0);
    const CVector Y = m_Matrix.GetColumn(1);
    const CVector Z = m_Matrix.GetColumn(2);
    CVector Line = tp::K_MATH::Negate(Y);
    Normal = Z;

    if (fabsf(Y.m_Y) > kLiesFlat)
    {
        // The front or the back, else one of the two sides; the ends do not count.
        const CVector Place = Entry - m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
        float Height = tp::K_MATH::Dot(Place, Z);

        if (fabsf(Height) < m_HalfSize.m_Z - kSurface)
        {
            Normal = X;
            Height = tp::K_MATH::Dot(X, Place);
        }

        Normal = Height <= 0.0f ? tp::K_MATH::Negate(Normal) : Normal;

        // Along the surface: where the link goes, or else downwards.
        const CVector Way = End - From;

        if (tp::K_MATH::HasLength(Way))
        {
            Line = tp::K_MATH::Cross(Normal, tp::K_MATH::Cross(tp::K_MATH::Normalize(Way), Normal));
        }
        else if (fabsf(Normal.m_Y) < kPointsUp)
        {
            Line = tp::K_MATH::Cross(tp::K_MATH::Cross(kUp, Normal), Normal);
            Line = tp::K_MATH::Normalize(Line.m_Y > 0.0f ? tp::K_MATH::Negate(Line) : Line);
        }
    }

    return LayOnLine(From, Length, Entry, Line, End);
}

std::unique_ptr<CChainCollisionBase> CChainCollisionBase::Create(const ChainShapeRecord& Record, const CModelMotionManager& Manager)
{
    const tp::mot::Cjf* pSkeleton = Manager.GetSkeleton();
    const int32_t Joint = pSkeleton->FindBone(Record.m_Joint);
    const int32_t OtherJoint = pSkeleton->FindBone(Record.m_OtherJoint);

    return Create(Record.m_Kind, Joint, OtherJoint >= 0 ? OtherJoint : Joint,
                  { Record.m_Offset[0], Record.m_Offset[1], Record.m_Offset[2] }, Record.m_Size, Manager);
}

/** @brief 0x140405750, 0x140405540 and 0x1404052C0 (read). */
std::unique_ptr<CChainCollisionBase> CChainCollisionBase::Create(ChainShapeRecord::Kind Kind, int32_t Joint, int32_t OtherJoint,
                                                                 const CVector& Offset, const std::array<float, 3>& Size,
                                                                 const CModelMotionManager& Manager)
{
    static constexpr float kShortest = 0.00001f;
    static constexpr float kStandIn = 0.01f;

    if (Joint < 0)
    {
        return nullptr;
    }

    const bool HasOther = OtherJoint >= 0;
    const CMatrix Matrix = Manager.GetBoneMatrix(Joint);
    const CVector Place = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector OtherPlace = HasOther ? Manager.GetBoneMatrix(OtherJoint).GetColumn(tp::K_MATH::kTranslationColumn) : Place;
    const CVector Turned = Matrix.GetColumn(0) * Offset.m_X + Matrix.GetColumn(1) * Offset.m_Y + Matrix.GetColumn(2) * Offset.m_Z;

    switch (Kind)
    {
    case ChainShapeRecord::Kind_Sphere:
        return std::make_unique<CChainCollisionSphere>(Turned + (HasOther ? (OtherPlace + Place) * 0.5f : Place), Size[0]);

    case ChainShapeRecord::Kind_Capsule:
    {
        const CVector Way = Place - OtherPlace;
        const CVector Half = (tp::K_MATH::HasLength(Way) ? tp::K_MATH::Normalize(Way) : kUp) * (Size[1] * 0.5f);
        const CVector Center = Turned + (Place + OtherPlace) * 0.5f;

        return std::make_unique<CChainCollisionCapsule>(Center + Half, Center - Half, Size[0]);
    }

    case ChainShapeRecord::Kind_Box:
    {
        const CVector Top = Place + Turned;
        CVector Bottom = HasOther ? OtherPlace + Turned : Matrix.GetColumn(0) * kStandIn + Top;

        if (tp::K_MATH::GetLength(Top - Bottom) <= kShortest)
        {
            Bottom = Matrix.GetColumn(0) + Top;
        }

        return std::make_unique<CChainCollisionBox>(Matrix.GetColumn(1), Top, Bottom, CVector{ Size[0], Size[1], Size[2] });
    }

    default:
        return nullptr;
    }
}
