#include "cgl/collision/Contacts.h"

namespace cgl::collision
{

static constexpr float kSmallest = 0.000001f; // 0x140AC7550: a coordinate or a product below this is 0
static constexpr float kTouching = 0.0001f;   // 0x140D4F01C: what is nearer counts as touched
static constexpr float kBehind = -0.0001f;    // 0x140AC7A94: how far behind a triangle still counts as its front

/** @brief The three corners of a triangle. */
struct Corners
{
    CVector m_A;
    CVector m_B;
    CVector m_C;
};

static Corners GetCorners(const MeshCandidate& Mesh, const CgoTriangle& Triangle) noexcept
{
    return { Mesh.m_pVertices[Triangle.m_Corners[0]], Mesh.m_pVertices[Triangle.m_Corners[1]], Mesh.m_pVertices[Triangle.m_Corners[2]] };
}

static CVector DropSmallest(const CVector& Point) noexcept
{
    return { kSmallest > fabsf(Point.m_X) ? 0.0f : Point.m_X, kSmallest > fabsf(Point.m_Y) ? 0.0f : Point.m_Y,
             kSmallest > fabsf(Point.m_Z) ? 0.0f : Point.m_Z };
}

/** @brief The front of a triangle, as long as the edges make it. */
static CVector GetNormal(const CVector& Edge1, const CVector& Edge2) noexcept
{
    const CVector Normal = Cross(Edge1, Edge2);

    return Normal * (1.0f / sqrtf(LengthSquared(Normal)));
}

/** @brief What stays the same when a contact is found, whatever was asked. */
static void SetFace(Contact& Nearest, size_t Index, const CgoTriangle& Triangle, const TrianglePlace& Place) noexcept
{
    Nearest.m_bHit = true;
    Nearest.m_Face = static_cast<uint16_t>(Index);
    Nearest.m_Surface = Triangle.m_Surface;
    Nearest.m_Place = Place;
    Nearest.m_Rest = 1.0f - Place.m_U - Place.m_V;
}

/** @brief Where a segment goes through the front of a triangle, by the way of Moeller and Trumbore. Inlined in 0x1400A80A0 (read). */
static bool CrossTriangle(const Segment& Ray, const Corners& Triangle, float& Distance, TrianglePlace& Place) noexcept
{
    const CVector Edge1 = Triangle.m_B - Triangle.m_A;
    const CVector Edge2 = Triangle.m_C - Triangle.m_A;
    const CVector P = Cross(Ray.m_Direction, Edge2);
    const float Determinant = Dot(P, Edge1);

    if (0.0f > Determinant)
    {
        return false;
    }

    if (kSmallest > Determinant)
    {
        const CVector Normal = Cross(Edge1, Edge2);

        if (fabsf(Dot(Triangle.m_A - Ray.m_Origin, Normal)) > 0.0f)
        {
            return false;
        }

        return CrossTriangleInPlane(Ray, Triangle.m_A, Triangle.m_B, Triangle.m_C, Distance, Place);
    }

    const CVector FromA = Ray.m_Origin - Triangle.m_A;
    const float U = Dot(FromA, P);

    if (0.0f > U || U > Determinant)
    {
        return false;
    }

    const CVector Q = Cross(FromA, Edge1);
    const float V = Dot(Q, Ray.m_Direction);

    if (0.0f > V || V + U > Determinant)
    {
        return false;
    }

    const float Factor = 1.0f / Determinant;
    const float Along = Dot(Q, Edge2) * Factor;

    if (0.0f > Along || Along > Ray.m_Length)
    {
        return false;
    }

    Distance = Along;
    Place = { Factor * U, Factor * V };

    return true;
}

void CastSegment(const Segment& Ray, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept
{
    bool HasHit = false;

    for (const MeshCandidate& Mesh : Meshes)
    {
        if (Mesh.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        Segment Local = Ray;

        if (Mesh.m_pPlacement != nullptr)
        {
            Local.m_Origin = TransformPoint(Mesh.m_pPlacement->m_Inverse, Ray.m_Origin);
            Local.m_Direction = TransformDirection(Mesh.m_pPlacement->m_Inverse, Ray.m_Direction);
        }

        bool HasLocalHit = false;

        for (size_t Index = 0; Index < Mesh.m_Triangles.size(); ++Index)
        {
            const Corners Exact = GetCorners(Mesh, Mesh.m_Triangles[Index]);
            const Corners Triangle = { DropSmallest(Exact.m_A), DropSmallest(Exact.m_B), DropSmallest(Exact.m_C) };
            float Distance = 0.0f;
            TrianglePlace Place;

            if (!CrossTriangle(Local, Triangle, Distance, Place) || !(Distance >= 0.0f) || !(Nearest.m_Distance > Distance))
            {
                continue;
            }

            Nearest.m_Distance = Distance;
            Nearest.m_Normal = GetNormal(Triangle.m_B - Triangle.m_A, Triangle.m_C - Triangle.m_A);
            SetFace(Nearest, Index, Mesh.m_Triangles[Index], Place);
            HasLocalHit = true;
        }

        if (HasLocalHit)
        {
            HasHit = true;
            Nearest.m_Instance = Mesh.m_Instance;

            if (Mesh.m_pPlacement != nullptr)
            {
                Nearest.m_Normal = TransformDirection(Mesh.m_pPlacement->m_Matrix, Nearest.m_Normal);
            }
        }
    }

    if (HasHit)
    {
        Nearest.m_Along = Nearest.m_Distance;
        Nearest.m_Point = Ray.m_Direction * Nearest.m_Distance + Ray.m_Origin;
    }
}

/** @brief A triangle that a point is in front of, and not farther away than Reach. */
struct NearTriangle
{
    CVector m_Point;
    CVector m_Normal;
    TrianglePlace m_Place;
    float m_Distance;
};

/** @brief The second half of both tests below. Inlined in 0x1400A96C0 and 0x1400A69C0 (read). */
static bool TouchTriangle(const CVector& Point, float Reach, const Corners& Triangle, NearTriangle& Near) noexcept
{
    const CVector Edge1 = Triangle.m_B - Triangle.m_A;
    const CVector Edge2 = Triangle.m_C - Triangle.m_A;

    Near.m_Normal = GetNormal(Edge1, Edge2);

    const float Height = Dot(Near.m_Normal, Point) - Dot(Near.m_Normal, Triangle.m_A);

    if (Height > Reach || kBehind > Height)
    {
        return false;
    }

    Near.m_Place = FindNearestInTriangle(Triangle.m_A - Point, Edge1, Edge2);
    Near.m_Point = Edge1 * Near.m_Place.m_U + Triangle.m_A + Edge2 * Near.m_Place.m_V;
    Near.m_Distance = sqrtf(LengthSquared(Near.m_Point - Point));

    if (Near.m_Distance > Reach)
    {
        return false;
    }

    if (kTouching > Near.m_Distance)
    {
        Near.m_Distance = 0.0f;
    }

    return true;
}

/** @brief Takes a contact from where its mesh was made to where it stands. */
static void PlaceContact(const MeshCandidate& Mesh, Contact& Nearest) noexcept
{
    Nearest.m_Instance = Mesh.m_Instance;

    if (Mesh.m_pPlacement != nullptr)
    {
        Nearest.m_Point = TransformPoint(Mesh.m_pPlacement->m_Matrix, Nearest.m_Point);
        Nearest.m_Normal = TransformDirection(Mesh.m_pPlacement->m_Matrix, Nearest.m_Normal);
    }
}

void TouchSphere(const Sphere& Ball, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept
{
    bool HasHit = false;

    for (const MeshCandidate& Mesh : Meshes)
    {
        if (Mesh.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        const CVector Center = Mesh.m_pPlacement != nullptr ? TransformPoint(Mesh.m_pPlacement->m_Inverse, Ball.m_Center) : Ball.m_Center;
        bool HasLocalHit = false;

        for (size_t Index = 0; Index < Mesh.m_Triangles.size(); ++Index)
        {
            NearTriangle Near;

            if (!TouchTriangle(Center, Ball.m_Radius, GetCorners(Mesh, Mesh.m_Triangles[Index]), Near) ||
                Nearest.m_Distance <= Near.m_Distance)
            {
                continue;
            }

            Nearest.m_Distance = Near.m_Distance;
            Nearest.m_Point = Near.m_Point;
            Nearest.m_Normal = Near.m_Normal;
            SetFace(Nearest, Index, Mesh.m_Triangles[Index], Near.m_Place);
            HasLocalHit = true;
        }

        if (HasLocalHit)
        {
            HasHit = true;
            PlaceContact(Mesh, Nearest);
        }
    }

    if (!HasHit)
    {
        return;
    }

    // Out of an edge or a corner the way is straight to the middle of the sphere.
    const CVector Way = Ball.m_Center - Nearest.m_Point;
    const float Squared = LengthSquared(Way);

    if (!(Squared <= 0.0f))
    {
        Nearest.m_Normal = Way * (1.0f / sqrtf(Squared));
    }
}

void TouchCapsule(const Capsule& Moved, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept
{
    bool HasHit = false;

    for (const MeshCandidate& Mesh : Meshes)
    {
        if (Mesh.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        Segment Local = Moved;

        if (Mesh.m_pPlacement != nullptr)
        {
            Local.m_Origin = TransformPoint(Mesh.m_pPlacement->m_Inverse, Moved.m_Origin);
            Local.m_Direction = TransformDirection(Mesh.m_pPlacement->m_Inverse, Moved.m_Direction);
        }

        bool HasLocalHit = false;

        for (size_t Index = 0; Index < Mesh.m_Triangles.size(); ++Index)
        {
            const Corners Triangle = GetCorners(Mesh, Mesh.m_Triangles[Index]);
            const float Along = FindNearestToTriangle(Local, Triangle.m_A, Triangle.m_B, Triangle.m_C);
            NearTriangle Near;

            if (!TouchTriangle(Local.m_Origin + Local.m_Direction * Along, Moved.m_Radius, Triangle, Near))
            {
                continue;
            }

            // Of two that are equally near, the one that is met first.
            if (!(Nearest.m_Distance > Near.m_Distance) && (Nearest.m_Distance < Near.m_Distance || !(Nearest.m_Along > Along)))
            {
                continue;
            }

            Nearest.m_Distance = Near.m_Distance;
            Nearest.m_Along = Along;
            Nearest.m_Point = Near.m_Point;
            Nearest.m_Normal = Near.m_Normal;
            SetFace(Nearest, Index, Mesh.m_Triangles[Index], Near.m_Place);
            HasLocalHit = true;
        }

        if (HasLocalHit)
        {
            HasHit = true;
            PlaceContact(Mesh, Nearest);
        }
    }

    if (HasHit && Nearest.m_Distance > kSmallest)
    {
        const CVector Way = Moved.m_Direction * Nearest.m_Along + Moved.m_Origin - Nearest.m_Point;

        Nearest.m_Normal = Way * (1.0f / sqrtf(LengthSquared(Way)));
    }
}

} // namespace cgl::collision
