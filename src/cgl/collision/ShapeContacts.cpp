#include "cgl/collision/Contacts.h"

namespace cgl::collision
{

static constexpr float kTouching = 0.0001f; // 0x140D4F01C: what is nearer counts as touched
static constexpr float kApart = 0.00001f;   // 0x140AC7314: a contact that is farther away gets the way to the capsule as its normal

static void SetFace(Contact& Nearest, Contact::FaceKind Kind, size_t Index, uint16_t Surface) noexcept
{
    Nearest.m_bHit = true;
    Nearest.m_Face = static_cast<uint16_t>(Index | Kind);
    Nearest.m_Surface = Surface;
    Nearest.m_Place = {};
    Nearest.m_Rest = 0.0f;
}

/** @brief A direction of length 1, or Otherwise if there is none. */
static CVector NormalizeOr(const CVector& Vector, const CVector& Otherwise) noexcept
{
    const float Squared = LengthSquared(Vector);

    return Squared > 0.0f ? Vector * (1.0f / sqrtf(Squared)) : Otherwise;
}

/** @brief Where a segment enters a sphere. Inlined in 0x1400AD240 (read). */
static bool CrossSphere(const Segment& Ray, const Sphere& Ball, float& Distance) noexcept
{
    const float Nearest = Dot(Ball.m_Center - Ray.m_Origin, Ray.m_Direction);
    const float Squared = LengthSquared(Ball.m_Center - (Ray.m_Direction * Nearest + Ray.m_Origin));
    const float SquaredRadius = Ball.m_Radius * Ball.m_Radius;

    if (Squared > SquaredRadius)
    {
        return false;
    }

    Distance = Nearest - sqrtf(SquaredRadius - Squared);

    return Distance == Clamp(Distance, 0.0f, Ray.m_Length);
}

void CastSegment(const Segment& Ray, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept
{
    bool HasHit = false;

    for (const ShapesCandidate& Set : Shapes)
    {
        if (Set.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        Segment Local = Ray;
        bool HasLocalHit = false;

        if (Set.m_pPlacement != nullptr)
        {
            Local.m_Origin = TransformPoint(Set.m_pPlacement->m_Inverse, Ray.m_Origin);
            Local.m_Direction = TransformDirection(Set.m_pPlacement->m_Inverse, Ray.m_Direction);
        }

        const auto Take = [&](float Distance, const CVector& Normal, Contact::FaceKind Kind, size_t Index, uint16_t Surface)
        {
            Nearest.m_Distance = Distance;
            Nearest.m_Normal = Normal;
            SetFace(Nearest, Kind, Index, Surface);
            HasLocalHit = true;
        };
        const auto IsNearer = [&Nearest](float Distance) { return Distance >= 0.0f && Nearest.m_Distance > Distance; };

        for (size_t Index = 0; Index < Set.m_Spheres.size(); ++Index)
        {
            const SphereShape& Shape = Set.m_Spheres[Index];
            float Distance;

            if (CrossSphere(Local, Shape.m_Sphere, Distance) && IsNearer(Distance))
            {
                const CVector Way = Local.m_Direction * Distance + Local.m_Origin - Shape.m_Sphere.m_Center;
                Take(Distance, NormalizeOr(Way, kAxisX), Contact::FaceKind_Sphere, Index, Shape.m_Surface);
            }
        }

        for (size_t Index = 0; Index < Set.m_Capsules.size(); ++Index)
        {
            const CapsuleShape& Shape = Set.m_Capsules[Index];
            float Distance;
            CVector AxisPoint;

            if (CrossCapsule(Local, Shape.m_Capsule, Distance, AxisPoint) && IsNearer(Distance))
            {
                const CVector Way = Local.m_Direction * Distance + Local.m_Origin - AxisPoint;
                Take(Distance, NormalizeOr(Way, kAxisX), Contact::FaceKind_Capsule, Index, Shape.m_Surface);
            }
        }

        for (size_t Index = 0; Index < Set.m_Boxes.size(); ++Index)
        {
            const BoxShape& Shape = Set.m_Boxes[Index];
            float Distance;
            CVector Normal;

            if (CrossBox(Local, Shape.m_Box, Distance, Normal) && IsNearer(Distance))
            {
                Take(Distance, Normal, Contact::FaceKind_Box, Index, Shape.m_Surface);
            }
        }

        if (HasLocalHit)
        {
            HasHit = true;
            Nearest.m_Instance = Set.m_Instance;

            if (Set.m_pPlacement != nullptr)
            {
                Nearest.m_Normal = TransformDirection(Set.m_pPlacement->m_Matrix, Nearest.m_Normal);
            }
        }
    }

    if (HasHit)
    {
        Nearest.m_Along = Nearest.m_Distance;
        Nearest.m_Point = Ray.m_Direction * Nearest.m_Distance + Ray.m_Origin;
    }
}

static void PlaceContact(const ShapesCandidate& Set, Contact& Nearest) noexcept
{
    Nearest.m_Instance = Set.m_Instance;

    if (Set.m_pPlacement != nullptr)
    {
        Nearest.m_Point = TransformPoint(Set.m_pPlacement->m_Matrix, Nearest.m_Point);
        Nearest.m_Normal = TransformDirection(Set.m_pPlacement->m_Matrix, Nearest.m_Normal);
    }
}

void TouchSphere(const Sphere& Ball, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept
{
    bool HasHit = false;

    for (const ShapesCandidate& Set : Shapes)
    {
        if (Set.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        const CVector Center = Set.m_pPlacement != nullptr ? TransformPoint(Set.m_pPlacement->m_Inverse, Ball.m_Center) : Ball.m_Center;
        bool HasLocalHit = false;

        const auto Take = [&](float Distance, const SurfacePoint& Place, Contact::FaceKind Kind, size_t Index, uint16_t Surface)
        {
            if (!(Nearest.m_Distance > Distance))
            {
                return;
            }

            Nearest.m_Distance = Distance;
            Nearest.m_Point = Place.m_Point;
            Nearest.m_Normal = Place.m_Normal;
            SetFace(Nearest, Kind, Index, Surface);
            HasLocalHit = true;
        };

        for (size_t Index = 0; Index < Set.m_Spheres.size(); ++Index)
        {
            const SphereShape& Shape = Set.m_Spheres[Index];
            const Sphere& Other = Shape.m_Sphere;
            const CVector Way = Center - Other.m_Center;
            const float Squared = LengthSquared(Way);
            const float Distance = sqrtf(Squared);

            if (Distance > Other.m_Radius + Ball.m_Radius)
            {
                continue;
            }

            const CVector Normal = Squared > 0.0f ? Way * (1.0f / Distance) : kAxisX;
            Take(Distance - Other.m_Radius, { Normal * Other.m_Radius + Other.m_Center, Normal }, Contact::FaceKind_Sphere, Index,
                 Shape.m_Surface);
        }

        for (size_t Index = 0; Index < Set.m_Capsules.size(); ++Index)
        {
            const CapsuleShape& Shape = Set.m_Capsules[Index];
            const TurnedCapsule& Other = Shape.m_Capsule;
            const CVector Axis = Turn(Other.m_Rotation, kAxisX);
            const float Along = Clamp(Dot(Axis, Center - Other.m_Start), 0.0f, Other.m_Length);
            const CVector OnAxis = Axis * Along + Other.m_Start;
            const CVector Way = Center - OnAxis;
            const float Squared = LengthSquared(Way);
            const float Distance = sqrtf(Squared);

            if (Distance > Other.m_Radius + Ball.m_Radius)
            {
                continue;
            }

            const CVector Normal = Squared > 0.0f ? Way * (1.0f / Distance) : Turn(Other.m_Rotation, kAxisY);
            Take(Distance - Other.m_Radius, { Normal * Other.m_Radius + OnAxis, Normal }, Contact::FaceKind_Capsule, Index,
                 Shape.m_Surface);
        }

        for (size_t Index = 0; Index < Set.m_Boxes.size(); ++Index)
        {
            const BoxShape& Shape = Set.m_Boxes[Index];
            const TurnedBox& Other = Shape.m_Box;
            SurfacePoint Place;
            const float Distance = FindNearestOnBox(Turn(Invert(Other.m_Rotation), Center - Other.m_Center), Other.m_HalfSize, Place);

            if (Distance > Ball.m_Radius)
            {
                continue;
            }

            Take(Distance, { Other.m_Center + Turn(Other.m_Rotation, Place.m_Point), Turn(Other.m_Rotation, Place.m_Normal) },
                 Contact::FaceKind_Box, Index, Shape.m_Surface);
        }

        if (HasLocalHit)
        {
            HasHit = true;
            PlaceContact(Set, Nearest);
        }
    }

    if (HasHit)
    {
        Nearest.m_Normal = NormalizeOr(Ball.m_Center - Nearest.m_Point, Nearest.m_Normal);
    }
}

void TouchCapsule(const Capsule& Moved, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept
{
    Capsule Asked = Moved;
    Asked.m_Origin = {}; // retail's mistake, see the header
    Asked.m_Direction = {};

    bool HasHit = false;

    for (const ShapesCandidate& Set : Shapes)
    {
        if (Set.m_Distance >= Nearest.m_Distance)
        {
            break;
        }

        Capsule Local = Asked;
        bool HasLocalHit = false;

        if (Set.m_pPlacement != nullptr)
        {
            Local.m_Origin = TransformPoint(Set.m_pPlacement->m_Inverse, Asked.m_Origin);
            Local.m_Direction = TransformDirection(Set.m_pPlacement->m_Inverse, Asked.m_Direction);
        }

        const auto Take =
            [&](float Distance, float Along, const SurfacePoint& Place, Contact::FaceKind Kind, size_t Index, uint16_t Surface)
        {
            if (!(Nearest.m_Distance > Distance) && (Nearest.m_Distance < Distance || !(Nearest.m_Along > Along)))
            {
                return;
            }

            Nearest.m_Distance = Distance;
            Nearest.m_Along = Along;
            Nearest.m_Point = Place.m_Point;
            Nearest.m_Normal = Place.m_Normal;
            SetFace(Nearest, Kind, Index, Surface);
            HasLocalHit = true;
        };

        // What a point of the capsule's middle line has to do with a round thing: a sphere, or the nearest point of another capsule.
        const auto TakeRound = [&](const CVector& Middle, float Radius, float Along, Contact::FaceKind Kind, size_t Index, uint16_t Surface)
        {
            CVector Way = Local.m_Direction * Along + Local.m_Origin - Middle;
            const float Squared = LengthSquared(Way);
            const float Distance = sqrtf(Squared);

            if (Distance > Radius + Local.m_Radius)
            {
                return;
            }

            if (!(Squared > 0.0f))
            {
                Way = MakeSquareTo(Local.m_Direction);
            }

            const CVector Normal = Way * (1.0f / sqrtf(LengthSquared(Way)));
            const float Between = Distance - Radius;

            Take(kTouching > Between ? 0.0f : Between, Along, { Normal * Radius + Middle, Normal }, Kind, Index, Surface);
        };

        for (size_t Index = 0; Index < Set.m_Spheres.size(); ++Index)
        {
            const SphereShape& Shape = Set.m_Spheres[Index];
            const float Along = Clamp(Dot(Shape.m_Sphere.m_Center - Local.m_Origin, Local.m_Direction), 0.0f, Local.m_Length);

            TakeRound(Shape.m_Sphere.m_Center, Shape.m_Sphere.m_Radius, Along, Contact::FaceKind_Sphere, Index, Shape.m_Surface);
        }

        for (size_t Index = 0; Index < Set.m_Capsules.size(); ++Index)
        {
            const CapsuleShape& Shape = Set.m_Capsules[Index];
            const TurnedCapsule& Other = Shape.m_Capsule;
            const Segment Axis = { Other.m_Start, Turn(Other.m_Rotation, kAxisX), Other.m_Length };
            const SegmentPlaces Places = FindNearestOnSegmentsCoarse(Local, Axis);

            TakeRound(Axis.m_Direction * Places.m_OnSecond + Axis.m_Origin, Other.m_Radius, Places.m_OnFirst, Contact::FaceKind_Capsule,
                      Index, Shape.m_Surface);
        }

        for (size_t Index = 0; Index < Set.m_Boxes.size(); ++Index)
        {
            const BoxShape& Shape = Set.m_Boxes[Index];
            SurfacePoint Place;
            float Along;
            float Distance;

            if (TouchBox(Local, Shape.m_Box, Place, Along, Distance))
            {
                Take(Distance, Along, Place, Contact::FaceKind_Box, Index, Shape.m_Surface);
            }
        }

        if (HasLocalHit)
        {
            HasHit = true;
            PlaceContact(Set, Nearest);
        }
    }

    if (HasHit && Nearest.m_Distance > kApart)
    {
        const CVector Way = Asked.m_Direction * Nearest.m_Along + Asked.m_Origin - Nearest.m_Point;

        Nearest.m_Normal = Way * (1.0f / sqrtf(LengthSquared(Way)));
    }
}

} // namespace cgl::collision
