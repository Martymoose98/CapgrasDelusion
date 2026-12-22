#include "cgl/collision/Volumes.h"

#include <algorithm>
#include <vector>

namespace cgl::collision
{

static constexpr float kHalf = 0.5f;
static constexpr float kIntersectionMargin = 0.0001f; // 0x140092350
static constexpr float kSphereTolerance = 0.0001f;    // 0x1407B83C0, on the squares of the distances
static constexpr float kFlatTolerance = 0.0001f;      // 0x1407B6210
static constexpr float kThird = 0.33333334f;
static constexpr float kTwentySeventh = 0.037037037f;
static constexpr float kQuarter = 0.25f;
static constexpr float kSqrt3 = 1.7320508f;
static constexpr float kSmallAxisSquared = 0.00001f; // 0x140AC7314
static constexpr float kSmallAxisFactor = 100000.0f; // 0x140AC7BA0
static constexpr float kNotSquareCosine = 0.1f;      // 0x1400AFDE0: main directions with a larger cosine between them are not used

extern const AxisBox kEmptyBox = { { FLT_MAX, FLT_MAX, FLT_MAX }, { -FLT_MAX, -FLT_MAX, -FLT_MAX } };

Segment MakeSegment(const CVector& From, const CVector& To) noexcept
{
    const Direction Way = MakeDirection(To - From);

    return { From, Way.m_Unit, Way.m_Length };
}

AxisBox MakeAxisBox(const TurnedBox& Box) noexcept
{
    const CVector& Half = Box.m_HalfSize;
    CVector Extent = Absolute(Turn(Box.m_Rotation, Half));

    Extent = Larger(Absolute(Turn(Box.m_Rotation, { -Half.m_X, Half.m_Y, Half.m_Z })), Extent);
    Extent = Larger(Absolute(Turn(Box.m_Rotation, { Half.m_X, -Half.m_Y, Half.m_Z })), Extent);
    Extent = Larger(Absolute(Turn(Box.m_Rotation, { Half.m_X, Half.m_Y, -Half.m_Z })), Extent);

    return { Box.m_Center - Extent, Extent + Box.m_Center };
}

AxisBox Intersect(const AxisBox& Left, const AxisBox& Right) noexcept
{
    const CVector Margin = { kIntersectionMargin, kIntersectionMargin, kIntersectionMargin };
    const AxisBox Shared = { Larger(Left.m_Min, Right.m_Min), Smaller(Left.m_Max, Right.m_Max) + Margin };

    if (Shared.m_Min.m_X > Shared.m_Max.m_X || Shared.m_Min.m_Y > Shared.m_Max.m_Y || Shared.m_Min.m_Z > Shared.m_Max.m_Z)
    {
        return kEmptyBox;
    }

    return Shared;
}

AxisBox MakeAxisBox(std::span<const CVector> Points) noexcept
{
    AxisBox Box = kEmptyBox;

    for (const CVector& Point : Points)
    {
        Box.m_Min = Smaller(Box.m_Min, Point);
        Box.m_Max = Larger(Box.m_Max, Point);
    }

    return Box;
}

/** @brief The sphere through three points, or round the two that are farthest apart if they are in a line. 0x1407B6790 (read). */
static Sphere MakeSphere(const CVector& A, const CVector& B, const CVector& C) noexcept
{
    const CVector ToB = B - A;
    const CVector ToC = C - A;
    const CVector Normal = Cross(ToB, ToC);
    const float SquaredB = LengthSquared(ToB);
    const float SquaredC = LengthSquared(ToC);
    const float SquaredNormal = LengthSquared(Normal);
    CVector Offset;

    if (SquaredNormal <= 0.0f)
    {
        if (Dot(ToC, ToB) > 0.0f)
        {
            Offset = SquaredB <= SquaredC ? ToC : ToB;
        }
        else
        {
            Offset = ToC + ToB;
        }

        Offset = Offset * kHalf;
    }
    else
    {
        Offset = (Cross(ToC, Normal) * SquaredB + Cross(Normal, ToB) * SquaredC) * (1.0f / (SquaredNormal + SquaredNormal));
    }

    return { Offset + A, sqrtf(LengthSquared(Offset)) };
}

/** @brief The sphere through four points; of four in a plane, the one through the three round the largest triangle. 0x1407B6210 (read). */
static Sphere MakeSphere(const CVector& A, const CVector& B, const CVector& C, const CVector& D) noexcept
{
    const CVector ToB = B - A;
    const CVector ToC = C - A;
    const CVector ToD = D - A;
    const float SquaredB = LengthSquared(ToB);
    const float SquaredC = LengthSquared(ToC);
    const float SquaredD = LengthSquared(ToD);

    if (SquaredB <= 0.0f || SquaredC <= 0.0f || SquaredD <= 0.0f)
    {
        return MakeSphere(B, C, D);
    }

    const CVector NormalBc = Cross(ToB, ToC);
    const CVector NormalDb = Cross(ToD, ToB);
    const CVector NormalCd = Cross(ToC, ToD);
    const float Volume = ToC.m_Z * ToB.m_Y * ToD.m_X - ToC.m_Y * ToB.m_Z * ToD.m_X + ToC.m_X * ToB.m_Z * ToD.m_Y -
                         ToC.m_Z * ToB.m_X * ToD.m_Y + ToC.m_Y * ToB.m_X * ToD.m_Z - ToC.m_X * ToB.m_Y * ToD.m_Z;

    if (fabsf(Volume) > kFlatTolerance)
    {
        const CVector Offset = (NormalDb * SquaredC + NormalBc * SquaredD + NormalCd * SquaredB) * (1.0f / (Volume + Volume));
        const float Radius = sqrtf(LengthSquared(Offset));

        if (Radius > 0.0f)
        {
            return { A + Offset, Radius };
        }
    }

    if (Dot(NormalCd, NormalBc) * Dot(NormalDb, NormalBc) > 0.0f)
    {
        return MakeSphere(B, C, D);
    }

    const float AreaBc = LengthSquared(NormalBc);
    const float AreaDb = LengthSquared(NormalDb);
    const float AreaCd = LengthSquared(NormalCd);

    if (AreaBc < AreaDb || AreaBc < AreaCd)
    {
        return MakeSphere(A, AreaDb <= AreaCd ? C : B, D);
    }

    return MakeSphere(A, B, C);
}

static bool IsOutside(const Sphere& Ball, const CVector& Point) noexcept
{
    return LengthSquared(Ball.m_Center - Point) - (Ball.m_Radius * Ball.m_Radius + 0.0f) > kSphereTolerance;
}

/** @brief The sphere round Count points that has the OnSphere points in front of them on it. 0x1407B7D20 (read). */
static Sphere MakeSphereWith(const CVector** ppPoints, int32_t Count, int32_t OnSphere) noexcept
{
    static constexpr int32_t kMostOnSphere = 4;
    Sphere Ball;

    switch (OnSphere)
    {
    case 0:
        break;
    case 1:
        Ball = { *ppPoints[-1], 0.0f };
        break;
    case 2:
    {
        const CVector Half = (*ppPoints[-2] - *ppPoints[-1]) * kHalf;
        Ball = { Half + *ppPoints[-1], sqrtf(LengthSquared(Half)) };
        break;
    }
    case 3:
        Ball = MakeSphere(*ppPoints[-1], *ppPoints[-2], *ppPoints[-3]);
        break;
    default:
        return MakeSphere(*ppPoints[-1], *ppPoints[-2], *ppPoints[-3], *ppPoints[-kMostOnSphere]);
    }

    bool HasNone = OnSphere == 0;

    for (int32_t Index = 0; Index < Count; ++Index)
    {
        if (!HasNone && !IsOutside(Ball, *ppPoints[Index]))
        {
            continue;
        }

        std::rotate(ppPoints, ppPoints + Index, ppPoints + Index + 1);
        Ball = MakeSphereWith(ppPoints + 1, Index, OnSphere + 1);
        HasNone = false;
    }

    return Ball;
}

Sphere MakeSmallestSphere(std::span<const CVector> Points)
{
    if (Points.empty())
    {
        return {};
    }

    std::vector<const CVector*> Order(Points.size());
    std::transform(Points.begin(), Points.end(), Order.begin(), [](const CVector& Point) { return &Point; });

    return MakeSphereWith(Order.data(), static_cast<int32_t>(Order.size()), 0);
}

Sphere MakeQuickSphere(std::span<const CVector> Points) noexcept
{
    if (Points.empty())
    {
        return {};
    }

    CVector Sum;

    for (const CVector& Point : Points)
    {
        Sum = Sum + Point;
    }

    const CVector Center = Sum * (1.0f / static_cast<float>(static_cast<int32_t>(Points.size())));
    float Squared = -1.0f;

    for (const CVector& Point : Points)
    {
        Squared = fmaxf(LengthSquared(Point - Center), Squared);
    }

    return { Center, Squared > 0.0f ? sqrtf(Squared) : Squared };
}

/** @brief How points lie round their middle: the parts of a matrix that is the same on both sides of its diagonal. */
struct Spread
{
    float m_Xx = 0.0f;
    float m_Yy = 0.0f;
    float m_Zz = 0.0f;
    float m_Xy = 0.0f;
    float m_Yz = 0.0f;
    float m_Xz = 0.0f;
};

/** @brief The direction that goes with one of the spread's three sizes, or nothing. 0x1400AFAE0 (read). */
static CVector FindMainDirection(const Spread& Points, float Size) noexcept
{
    float X = Points.m_Xx - Size;
    float Y = Points.m_Yy - Size;
    float Z = Points.m_Zz - Size;
    const float Xy = Points.m_Xy;
    const float Yz = Points.m_Yz;
    const float Xz = Points.m_Xz;
    CVector Result = { Xy * Yz - Y * Xz, Xy * Xz - X * Yz, X * Y - Xy * Xy };

    if (LengthSquared(Result) <= 0.0f)
    {
        // The rows are all in a line: any row that is not empty says enough.
        if (X != 0.0f || Xy != 0.0f || Xz != 0.0f)
        {
            Y = Xy;
            Z = Xz;
        }
        else if (Y != 0.0f || Yz != 0.0f)
        {
            Z = Yz;
            X = Xy;
        }
        else if (Z != 0.0f)
        {
            X = Xz;
            Y = Yz;
        }
        else
        {
            X = kAxisX.m_X;
            Y = kAxisX.m_Y;
            Z = kAxisX.m_Z;
        }

        Result = { X == 0.0f ? 0.0f : 1.0f, Y == 0.0f ? 0.0f : 1.0f, Z == 0.0f ? 0.0f : 1.0f / Z * (Y - X) };
    }

    const float Squared = LengthSquared(Result);

    if (Squared > kSmallAxisSquared)
    {
        return Result * (1.0f / sqrtf(Squared));
    }

    Result = Result * kSmallAxisFactor;
    const float LargerSquared = LengthSquared(Result);

    return LargerSquared > 0.0f ? Result * (1.0f / sqrtf(LargerSquared)) : CVector{};
}

struct MainDirections
{
    CVector m_First = kAxisX;
    CVector m_Second = kAxisY;
    CVector m_Third = kAxisZ;
};

static bool IsNothing(const CVector& Vector) noexcept { return Vector.m_X == 0.0f && Vector.m_Y == 0.0f && Vector.m_Z == 0.0f; }

/** @brief One direction is known: any two that are square to it and to each other. Inlined in 0x1400AFDE0 (read). */
static MainDirections CompleteDirections(const CVector& First) noexcept
{
    CVector Second = Cross(kAxisY, First);

    if (LengthSquared(Second) < kSmallAxisSquared)
    {
        Second = Cross(kAxisX, First);
    }

    Second = Second * (1.0f / sqrtf(LengthSquared(Second)));

    return { First, Second, Cross(First, Second) };
}

/** @brief 0x1400AFDE0 (read). */
static MainDirections FindMainDirections(const Spread& Points, const float (&Sizes)[3]) noexcept
{
    static constexpr uint32_t kFirst = 1;
    static constexpr uint32_t kSecond = 2;
    static constexpr uint32_t kThirdBit = 4;
    static constexpr uint32_t kAll = kFirst | kSecond | kThirdBit;
    MainDirections Found = { FindMainDirection(Points, Sizes[0]), FindMainDirection(Points, Sizes[1]),
                             FindMainDirection(Points, Sizes[2]) };

    const uint32_t Missing =
        (IsNothing(Found.m_First) ? kFirst : 0) | (IsNothing(Found.m_Second) ? kSecond : 0) | (IsNothing(Found.m_Third) ? kThirdBit : 0);

    if (Missing == kAll)
    {
        return {};
    }

    const uint32_t Askew = (fabsf(Dot(Found.m_First, Found.m_Second)) > kNotSquareCosine ? kFirst : 0) |
                           (fabsf(Dot(Found.m_First, Found.m_Third)) > kNotSquareCosine ? kSecond : 0) |
                           (fabsf(Dot(Found.m_Third, Found.m_Second)) > kNotSquareCosine ? kThirdBit : 0);
    const uint32_t MissingFirst = (Missing & kFirst) != 0 ? kThirdBit : 0;

    if (Askew == kAll || ((MissingFirst | (Missing & kSecond) | (Missing >> 2)) & Askew) != 0)
    {
        return {};
    }

    const uint32_t MissingTwo = Missing & (MissingFirst | (Missing >> 1));

    if (MissingTwo != 0)
    {
        return CompleteDirections((MissingTwo & kFirst) != 0      ? Found.m_Third
                                  : (MissingTwo & kThirdBit) != 0 ? Found.m_Second
                                                                  : Found.m_First);
    }

    if (((Missing | Askew) & kFirst) != 0)
    {
        Found.m_First = Cross(Found.m_Second, Found.m_Third);
    }
    else if ((Missing & kSecond) != 0 || (Askew & kThirdBit) != 0)
    {
        Found.m_Second = Cross(Found.m_Third, Found.m_First);
    }
    else if ((Missing & kThirdBit) != 0 || (Askew & kSecond) != 0)
    {
        Found.m_Third = Cross(Found.m_First, Found.m_Second);
    }

    return Found;
}

/** @brief The three sizes are the answers of an equation of the third degree, found with a cosine. 0x1400B0470 (read). */
static MainDirections FindMainDirections(const Spread& Points) noexcept
{
    const float Xx = Points.m_Xx;
    const float Yy = Points.m_Yy;
    const float Zz = Points.m_Zz;
    const float XySquared = Points.m_Xy * Points.m_Xy;
    const float YzSquared = Points.m_Yz * Points.m_Yz;
    const float XzSquared = Points.m_Xz * Points.m_Xz;
    const float Mixed = Points.m_Yz * Points.m_Xy * Points.m_Xz;

    const float B = -(Yy + Xx + Zz);
    const float C = Zz * Yy + Yy * Xx + Zz * Xx - (XySquared + YzSquared + XzSquared);
    const float BSquared = B * B;
    const float Q = XySquared * Zz + YzSquared * Xx + XzSquared * Yy - (Mixed + Mixed) - Yy * Xx * Zz - C * B * kThird +
                    (BSquared * B + BSquared * B) * kTwentySeventh;
    const float QuarterQ = Q * Q * kQuarter;
    const float P = C - BSquared * kThird;
    const float Discriminant = P * P * P * kTwentySeventh + QuarterQ;

    if (Discriminant > 0.0f)
    {
        return {};
    }

    float Sizes[3];

    if (Discriminant == 0.0f && Q == 0.0f)
    {
        Sizes[0] = Sizes[1] = Sizes[2] = B * -kThird;
    }
    else
    {
        const float Root = sqrtf(QuarterQ - Discriminant);
        const float Radius = Root >= 0.0f ? powf(Root, kThird) : -powf(-Root, kThird);
        const float Angle = acosf(-(1.0f / (Root + Root) * Q)) * kThird;
        const float Cosine = cosf(Angle);
        const float Sine = sinf(Angle) * kSqrt3;
        const float Shift = B * kThird;

        Sizes[0] = (Radius + Radius) * Cosine - Shift;
        Sizes[1] = -((Sine + Cosine) * Radius) - Shift;
        Sizes[2] = -((Cosine - Sine) * Radius) - Shift;
    }

    return FindMainDirections(Points, Sizes);
}

static CQuaternion Normalize(const CQuaternion& Rotation) noexcept
{
    const float Factor =
        1.0f / sqrtf(Rotation.m_X * Rotation.m_X + Rotation.m_Y * Rotation.m_Y + Rotation.m_Z * Rotation.m_Z + Rotation.m_W * Rotation.m_W);

    return { Factor * Rotation.m_X, Factor * Rotation.m_Y, Factor * Rotation.m_Z, Factor * Rotation.m_W };
}

TurnedBox MakeTurnedBox(std::span<const CVector> Points) noexcept
{
    if (Points.empty())
    {
        return {};
    }

    const float Share = 1.0f / static_cast<float>(static_cast<int32_t>(Points.size()));
    CVector Middle;

    for (const CVector& Point : Points)
    {
        Middle = Middle + Point * Share;
    }

    Spread Lie;

    for (const CVector& Point : Points)
    {
        const CVector Offset = Point - Middle;

        Lie.m_Xx += Offset.m_X * Offset.m_X;
        Lie.m_Yy += Offset.m_Y * Offset.m_Y;
        Lie.m_Zz += Offset.m_Z * Offset.m_Z;
        Lie.m_Xy += Offset.m_X * Offset.m_Y;
        Lie.m_Yz += Offset.m_Y * Offset.m_Z;
        Lie.m_Xz += Offset.m_X * Offset.m_Z;
    }

    const MainDirections Axes =
        FindMainDirections({ Lie.m_Xx * Share, Lie.m_Yy * Share, Lie.m_Zz * Share, Lie.m_Xy * Share, Lie.m_Yz * Share, Lie.m_Xz * Share });
    const CVector& A = Axes.m_First;
    const CVector& B = Axes.m_Second;
    const CVector& C = Axes.m_Third;
    const float Determinant = B.m_X * C.m_Y * A.m_Z - C.m_X * B.m_Y * A.m_Z + C.m_X * A.m_Y * B.m_Z - A.m_X * C.m_Y * B.m_Z +
                              A.m_X * B.m_Y * C.m_Z - B.m_X * A.m_Y * C.m_Z;
    const float Sign = 0.0f > Determinant ? -1.0f : 1.0f;

    const CQuaternion Rotation = Normalize(MakeQuaternion({ { { A.m_X * Sign, A.m_Y * Sign, A.m_Z * Sign },
                                                              { B.m_X * Sign, B.m_Y * Sign, B.m_Z * Sign },
                                                              { C.m_X * Sign, C.m_Y * Sign, C.m_Z * Sign } } }));
    const auto M = MakeMatrix(Rotation);
    const auto& R = M.m_Rows;
    AxisBox Local = kEmptyBox;

    for (const CVector& Point : Points)
    {
        const CVector Inside = { Dot(Point, { R[0][0], R[1][0], R[2][0] }), Dot(Point, { R[0][1], R[1][1], R[2][1] }),
                                 Dot(Point, { R[0][2], R[1][2], R[2][2] }) };

        Local.m_Min = Smaller(Local.m_Min, Inside);
        Local.m_Max = Larger(Local.m_Max, Inside);
    }

    const CVector Center = (Local.m_Max + Local.m_Min) * kHalf;

    return { Rotation,
             { Dot({ R[0][0], R[0][1], R[0][2] }, Center), Dot({ R[1][0], R[1][1], R[1][2] }, Center),
               Dot({ R[2][0], R[2][1], R[2][2] }, Center) },
             (Local.m_Max - Local.m_Min) * kHalf };
}

Bounds TransformBounds(const CMatrix& Matrix, const Bounds& Local) noexcept
{
    const auto& Rows = Matrix.m_Rows;
    const CQuaternion Rotation = MakeQuaternion(
        { { { Rows[0][0], Rows[0][1], Rows[0][2] }, { Rows[1][0], Rows[1][1], Rows[1][2] }, { Rows[2][0], Rows[2][1], Rows[2][2] } } });

    const Sphere Ball = { TransformPoint(Matrix, Local.m_Sphere.m_Center), Local.m_Sphere.m_Radius };
    const TurnedBox Turned = { Multiply(Rotation, Local.m_Turned.m_Rotation), TransformPoint(Matrix, Local.m_Turned.m_Center),
                               Local.m_Turned.m_HalfSize };

    const CVector Radius = { Ball.m_Radius, Ball.m_Radius, Ball.m_Radius };
    const AxisBox RoundSphere = { Ball.m_Center - Radius, Ball.m_Center + Radius };

    const AxisBox& Box = Local.m_Box;
    const TurnedBox MovedBox = { Rotation, TransformPoint(Matrix, (Box.m_Min + Box.m_Max) * kHalf), (Box.m_Max - Box.m_Min) * kHalf };

    // Each of the three is too large in its own way, so what they share is the best there is.
    return { Ball, Intersect(Intersect(RoundSphere, MakeAxisBox(Turned)), MakeAxisBox(MovedBox)), Turned };
}

} // namespace cgl::collision
