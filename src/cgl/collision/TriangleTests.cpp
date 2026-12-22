#include "cgl/collision/TriangleTests.h"

namespace cgl::collision
{

static constexpr float kSmallestDeterminant = 0.00000001f; // 0x1400A5FB0
static constexpr float kParallel = 0.000001f;              // 0x140AC7550
static constexpr float kParallelCoarse = 0.00001f;         // 0x140AC7314
static constexpr float kMeetingSquared = 0.000001f;        // 0x140AC7550: an edge that is nearer than this is met

TrianglePlace FindNearestInTriangle(const CVector& FromPoint, const CVector& Edge1, const CVector& Edge2) noexcept
{
    static constexpr uint32_t kPastThird = 1; // outside the edge between the corners B and C
    static constexpr uint32_t kUBelow = 2;
    static constexpr uint32_t kVBelow = 4;

    const float A = LengthSquared(Edge1);
    const float C = LengthSquared(Edge2);
    const float B = Dot(Edge2, Edge1);
    const float D = Dot(FromPoint, Edge1);
    const float E = Dot(FromPoint, Edge2);
    const float Factor = 1.0f / Larger(fabsf(C * A - B * B), kSmallestDeterminant);
    const float U = (E * B - D * C) * Factor;
    const float V = (D * B - E * A) * Factor;
    const uint32_t Outside = (V + U > 1.0f ? kPastThird : 0) | (U >= 0.0f ? 0 : kUBelow) | (V >= 0.0f ? 0 : kVBelow);

    TrianglePlace Place;

    switch (Outside)
    {
    case 0:
        return { U, V };
    case kPastThird:
    case kPastThird | kUBelow:
        Place.m_U = 1.0f / (A - (B + B) + C) * (E + C - (D + B));
        Place.m_V = 1.0f - Place.m_U;
        break;
    case kPastThird | kVBelow:
        // Retail's: D stands on both sides, so of the point only the side it is on counts here.
        Place.m_V = 1.0f / (A - (B + B) + C) * (D + A - (D + B));
        Place.m_U = 1.0f - Place.m_V;
        break;
    default:
    {
        const bool OnEdge2 = Outside == kUBelow || (Outside != kVBelow && D >= 0.0f);

        Place = OnEdge2 ? TrianglePlace{ 0.0f, -(1.0f / C * E) } : TrianglePlace{ -(1.0f / A * D), 0.0f };
        break;
    }
    }

    return { Clamp(Place.m_U, 0.0f, 1.0f), Clamp(Place.m_V, 0.0f, 1.0f) };
}

/** @brief What both ways to find the nearest places start with. */
struct SegmentPair
{
    float m_Cosine;
    float m_First;  // the way to the start of the second, along the first
    float m_Second; // the same along the second
    float m_Determinant;
};

static SegmentPair MakePair(const Segment& First, const Segment& Second) noexcept
{
    const CVector Way = Second.m_Origin - First.m_Origin;
    const float Cosine = Dot(First.m_Direction, Second.m_Direction);

    return { Cosine, Dot(First.m_Direction, Way), Dot(Second.m_Direction, Way), 1.0f - Cosine * Cosine };
}

/** @brief Of two segments that run side by side: the start of the first, and what is nearest to it. */
static SegmentPlaces FindNearestSideBySide(const SegmentPair& Pair, float FirstLength, float SecondLength) noexcept
{
    const float Wanted = -Pair.m_Second;
    const float OnSecond = Clamp(Wanted, 0.0f, SecondLength);

    if (Wanted == OnSecond)
    {
        return { 0.0f, OnSecond };
    }

    return { Clamp(OnSecond * Pair.m_Cosine + Pair.m_First, 0.0f, FirstLength), OnSecond };
}

SegmentPlaces FindNearestOnSegments(const Segment& First, const Segment& Second) noexcept
{
    const SegmentPair Pair = MakePair(First, Second);

    if (!(fabsf(Pair.m_Determinant) >= kParallel))
    {
        return FindNearestSideBySide(Pair, First.m_Length, Second.m_Length);
    }

    const float Factor = 1.0f / Pair.m_Determinant;
    const float LineFirst = (Pair.m_First - Pair.m_Second * Pair.m_Cosine) * Factor;
    float OnFirst = LineFirst;
    float OnSecond = (Pair.m_First * Pair.m_Cosine - Pair.m_Second) * Factor;
    float ClampedFirst = Clamp(OnFirst, 0.0f, First.m_Length);
    const float ClampedSecond = Clamp(OnSecond, 0.0f, Second.m_Length);

    if (OnSecond != ClampedSecond)
    {
        OnSecond = ClampedSecond;
        OnFirst = ClampedSecond * Pair.m_Cosine + Pair.m_First;
        ClampedFirst = Clamp(OnFirst, 0.0f, First.m_Length);
    }

    if (OnFirst != ClampedFirst)
    {
        // Unless the first answer was inside the first segment, or left it at the other end, the second one has to follow it back.
        if (OnFirst == LineFirst || Larger(OnFirst, LineFirst) < 0.0f || Smaller(OnFirst, LineFirst) > First.m_Length)
        {
            OnSecond = Clamp(ClampedFirst * Pair.m_Cosine - Pair.m_Second, 0.0f, Second.m_Length);
        }

        OnFirst = ClampedFirst;
    }

    return { OnFirst, OnSecond };
}

SegmentPlaces FindNearestOnSegmentsCoarse(const Segment& First, const Segment& Second) noexcept
{
    const SegmentPair Pair = MakePair(First, Second);

    if (!(fabsf(Pair.m_Determinant) >= kParallelCoarse))
    {
        return FindNearestSideBySide(Pair, First.m_Length, Second.m_Length);
    }

    const float Factor = 1.0f / Pair.m_Determinant;
    const float LineFirst = (Pair.m_First - Pair.m_Second * Pair.m_Cosine) * Factor;
    const float LineSecond = (Pair.m_First * Pair.m_Cosine - Pair.m_Second) * Factor;
    const float Length = First.m_Length;
    float OnFirst = Clamp(LineFirst, 0.0f, Length);
    float OnSecond = Clamp(LineSecond, 0.0f, Second.m_Length);

    if (OnSecond != LineSecond)
    {
        const float Wanted = OnSecond * Pair.m_Cosine + Pair.m_First;
        OnFirst = Clamp(Wanted, 0.0f, Length);

        if (OnFirst != Wanted && ((LineFirst < 0.0f && Wanted < 0.0f) || (LineFirst > Length && Wanted > Length)))
        {
            OnSecond = Clamp(OnFirst * Pair.m_Cosine - Pair.m_Second, 0.0f, Second.m_Length);
        }
    }

    return { OnFirst, OnSecond };
}

static CVector GetPoint(const Segment& Line, float Distance) noexcept { return Line.m_Direction * Distance + Line.m_Origin; }

/** @brief The three edges as both callers go round them: from A to C, from B to A, from C to B. */
struct TriangleEdges
{
    Segment m_Edges[3];
};

static Segment MakeEdge(const CVector& From, const CVector& To) noexcept { return MakeSegment(From, To); }

/** @brief Where a segment comes nearest to an edge, and how near that is, squared. */
struct EdgeMeeting
{
    SegmentPlaces m_Places;
    float m_Squared;
};

static EdgeMeeting MeetEdge(const Segment& Ray, const Segment& Edge) noexcept
{
    const SegmentPlaces Places = FindNearestOnSegments(Ray, Edge);

    return { Places, LengthSquared(GetPoint(Ray, Places.m_OnFirst) - GetPoint(Edge, Places.m_OnSecond)) };
}

bool CrossTriangleInPlane(const Segment& Ray, const CVector& A, const CVector& B, const CVector& C, float& Distance,
                          TrianglePlace& Place) noexcept
{
    const EdgeMeeting AtoC = MeetEdge(Ray, MakeEdge(A, C));
    const EdgeMeeting BtoA = MeetEdge(Ray, MakeEdge(B, A));
    const EdgeMeeting CtoB = MeetEdge(Ray, MakeEdge(C, B));
    float Nearest = FLT_MAX;
    bool Meets = false;

    // The places on the edges are lengths, and stand here as if they were parts of the edge. Retail's.
    if (kMeetingSquared >= AtoC.m_Squared && Nearest > AtoC.m_Places.m_OnFirst)
    {
        Nearest = AtoC.m_Places.m_OnFirst;
        Place = { 0.0f, AtoC.m_Places.m_OnSecond };
        Meets = true;
    }

    if (kMeetingSquared >= BtoA.m_Squared && Nearest > BtoA.m_Places.m_OnFirst)
    {
        Nearest = BtoA.m_Places.m_OnFirst;
        Place = { 1.0f - BtoA.m_Places.m_OnSecond, 0.0f };
        Meets = true;
    }

    if (kMeetingSquared >= CtoB.m_Squared && Nearest > CtoB.m_Places.m_OnFirst)
    {
        Nearest = CtoB.m_Places.m_OnFirst;
        Place = { CtoB.m_Places.m_OnSecond, 1.0f - CtoB.m_Places.m_OnSecond };
        Meets = true;
    }

    if (Meets)
    {
        Distance = Nearest;
    }

    return Meets;
}

/** @brief 0x1400A5280 (read). */
static float FindNearestToEdges(const Segment& Ray, const CVector& A, const CVector& B, const CVector& C) noexcept
{
    const EdgeMeeting AtoC = MeetEdge(Ray, MakeEdge(A, C));
    const EdgeMeeting BtoA = MeetEdge(Ray, MakeEdge(B, A));
    const EdgeMeeting CtoB = MeetEdge(Ray, MakeEdge(C, B));
    const float Nearest = Smaller(Smaller(AtoC.m_Squared, BtoA.m_Squared), CtoB.m_Squared);

    if (Nearest >= CtoB.m_Squared)
    {
        return CtoB.m_Places.m_OnFirst;
    }

    return Nearest >= BtoA.m_Squared ? BtoA.m_Places.m_OnFirst : AtoC.m_Places.m_OnFirst;
}

float FindNearestToTriangle(const Segment& Ray, const CVector& A, const CVector& B, const CVector& C) noexcept
{
    const CVector Edge1 = B - A;
    const CVector Edge2 = C - A;
    const CVector P = Cross(Ray.m_Direction, Edge2);
    const float Determinant = Dot(P, Edge1);

    if (kParallel > fabsf(Determinant))
    {
        return FindNearestToEdges(Ray, A, B, C);
    }

    const float Factor = 1.0f / Determinant;
    const CVector FromA = Ray.m_Origin - A;
    const float U = Dot(FromA, P) * Factor;

    if (0.0f > U)
    {
        return FindNearestOnSegments(Ray, MakeEdge(A, C)).m_OnFirst;
    }

    const CVector Q = Cross(FromA, Edge1);
    const float V = Dot(Q, Ray.m_Direction) * Factor;

    if (0.0f > V)
    {
        return FindNearestOnSegments(Ray, MakeEdge(A, B)).m_OnFirst;
    }

    if (V + U > 1.0f)
    {
        return FindNearestOnSegments(Ray, MakeEdge(B, C)).m_OnFirst;
    }

    return Clamp(Dot(Q, Edge2) * Factor, 0.0f, Ray.m_Length);
}

} // namespace cgl::collision
