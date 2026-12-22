#include "cgl/collision/CollisionManager.h"

#include <cstdlib>
#include <cstring>

#include "capgras/Log.h"

namespace cgl::collision
{

static constexpr uint32_t kIndexMask = 0xFFFF;
static constexpr float kHalf = 0.5f;

void ShapeSet::AddCapsule(const Capsule& Shape, uint16_t Surface)
{
    m_Capsules.push_back({ { MakeTurnFromX(Shape.m_Direction), Shape.m_Origin, Shape.m_Length, Shape.m_Radius }, Surface });
}

static void Include(AxisBox& Box, const AxisBox& Other) noexcept
{
    Box.m_Min = Smaller(Box.m_Min, Other.m_Min);
    Box.m_Max = Larger(Box.m_Max, Other.m_Max);
}

Bounds ShapeSet::MakeBounds(void) const noexcept
{
    AxisBox Box = kEmptyBox;

    for (const SphereShape& Shape : m_Spheres)
    {
        const CVector Radius = { Shape.m_Sphere.m_Radius, Shape.m_Sphere.m_Radius, Shape.m_Sphere.m_Radius };
        Include(Box, { Shape.m_Sphere.m_Center - Radius, Shape.m_Sphere.m_Center + Radius });
    }

    for (const CapsuleShape& Shape : m_Capsules)
    {
        const TurnedCapsule& Source = Shape.m_Capsule;
        const CVector Radius = { Source.m_Radius, Source.m_Radius, Source.m_Radius };
        const CVector End = Turn(Source.m_Rotation, kAxisX) * Source.m_Length + Source.m_Start;
        Include(Box, { Smaller(Source.m_Start, End) - Radius, Larger(Source.m_Start, End) + Radius });
    }

    for (const BoxShape& Shape : m_Boxes)
    {
        Include(Box, MakeAxisBox(Shape.m_Box));
    }

    if (Box.m_Min.m_X > Box.m_Max.m_X || Box.m_Min.m_Y > Box.m_Max.m_Y || Box.m_Min.m_Z > Box.m_Max.m_Z)
    {
        Box = {};
    }

    const CVector Center = (Box.m_Max + Box.m_Min) * kHalf;
    const CVector HalfSize = (Box.m_Max - Box.m_Min) * kHalf;

    return { { Center, sqrtf(LengthSquared(HalfSize)) }, Box, { {}, Center, HalfSize } };
}

CollisionManager::CollisionManager(void) : m_Grid(kMaxPlacedMeshes + kMaxPlacedShapes) {}

/** @brief The first free place, as in retail. 0x14009E860 (read). The capacity itself says that there is none. */
template <typename T>
uint32_t CollisionManager::FindFree(std::vector<std::unique_ptr<T>>& Pool, uint32_t Capacity)
{
    for (uint32_t Index = 0; Index < Pool.size(); ++Index)
    {
        if (!Pool[Index])
        {
            return Index;
        }
    }

    if (Pool.size() < Capacity)
    {
        Pool.emplace_back();

        return static_cast<uint32_t>(Pool.size()) - 1;
    }

    capgras::Log("collision: no room for more than %u of a kind", Capacity);

    return Capacity;
}

static bool HasArea(const std::vector<CVector>& Vertices, const CgoTriangle& Triangle) noexcept
{
    const CVector& A = Vertices[Triangle.m_Corners[0]];

    return LengthSquared(Cross(Vertices[Triangle.m_Corners[1]] - A, Vertices[Triangle.m_Corners[2]] - A)) > 0.0f;
}

CollisionManager::Id CollisionManager::AddMesh(const MeshView& Source)
{
    if (Source.m_VertexCount == 0 || Source.m_Triangles.empty())
    {
        return kNone;
    }

    const uint32_t Index = FindFree(m_Meshes, kMaxMeshes);

    if (Index == kMaxMeshes)
    {
        return kNone;
    }

    auto New = std::make_unique<Mesh>();
    New->m_Kind = Source.m_Vertices;
    New->m_Bone = Source.m_Bone;
    New->m_Vertices.reserve(Source.m_VertexCount);

    for (uint32_t Vertex = 0; Vertex < Source.m_VertexCount; ++Vertex)
    {
        New->m_Vertices.push_back(Source.GetPosition(Vertex));
    }

    if (New->m_Kind != CgoMesh::Vertices_Fixed)
    {
        New->m_pAtRest = std::make_shared<const std::vector<uint8_t>>(Source.m_VertexBytes.begin(), Source.m_VertexBytes.end());
    }

    for (const CgoTriangle& Triangle : Source.m_Triangles)
    {
        if (HasArea(New->m_Vertices, Triangle))
        {
            New->m_Triangles.push_back(Triangle);
        }
    }

    New->m_Bounds = { MakeSmallestSphere(New->m_Vertices), MakeAxisBox(New->m_Vertices), MakeTurnedBox(New->m_Vertices) };
    m_Meshes[Index] = std::move(New);

    return Index | kMeshBit;
}

Mesh* CollisionManager::FindMesh(Id Which) const noexcept
{
    const uint32_t Index = Which & kIndexMask;

    return (Which & kMeshBit) != 0 && Index < m_Meshes.size() ? m_Meshes[Index].get() : nullptr;
}

const Mesh* CollisionManager::GetMesh(Id Which) const noexcept { return FindMesh(Which); }

CollisionManager::Id CollisionManager::CopyMesh(Id Source)
{
    const Mesh* pSource = GetMesh(Source);

    if (pSource == nullptr)
    {
        return kNone;
    }

    const uint32_t Index = FindFree(m_Meshes, kMaxMeshes);

    if (Index == kMaxMeshes)
    {
        return kNone;
    }

    m_Meshes[Index] = std::make_unique<Mesh>(*pSource);

    return Index | kMeshBit;
}

void CollisionManager::RemoveMesh(Id Which) noexcept
{
    if (GetMesh(Which) != nullptr)
    {
        m_Meshes[Which & kIndexMask].reset();
    }
}

CollisionManager::Id CollisionManager::AddShapes(ShapeSet Source)
{
    const uint32_t Index = FindFree(m_ShapeSets, kMaxShapeSets);

    if (Index == kMaxShapeSets)
    {
        return kNone;
    }

    m_ShapeSets[Index] = std::make_unique<ShapeSet>(std::move(Source));

    return Index | kShapesBit;
}

void CollisionManager::RemoveShapes(Id Which) noexcept
{
    const uint32_t Index = Which & kIndexMask;

    if ((Which & kShapesBit) != 0 && Index < m_ShapeSets.size())
    {
        m_ShapeSets[Index].reset();
    }
}

std::vector<std::unique_ptr<Instance>>& CollisionManager::GetPool(Id Placed) noexcept
{
    return (Placed & kPlacedMeshBit) != 0 ? m_PlacedMeshes : m_PlacedShapes;
}

/** @brief 0x14009F130 and 0x14009F090 (read). */
Instance* CollisionManager::FindInstance(Id Placed) const noexcept
{
    const uint32_t Index = Placed & kIndexMask;

    if ((Placed & kPlacedMeshBit) != 0)
    {
        return Index < m_PlacedMeshes.size() ? m_PlacedMeshes[Index].get() : nullptr;
    }

    return (Placed & kPlacedShapesBit) != 0 && Index < m_PlacedShapes.size() ? m_PlacedShapes[Index].get() : nullptr;
}

const Instance* CollisionManager::GetInstance(Id Placed) const noexcept { return FindInstance(Placed); }

void CollisionManager::UpdateBounds(Instance& Thing) noexcept
{
    const Bounds Local = Thing.m_pMesh != nullptr ? Thing.m_pMesh->m_Bounds : Thing.m_pShapes->MakeBounds();

    Thing.m_Bounds = Thing.m_pPlacement ? TransformBounds(Thing.m_pPlacement->m_Matrix, Local) : Local;
}

CollisionManager::Id CollisionManager::Place(Id What, uint32_t Groups) { return Place(What, nullptr, Groups); }

CollisionManager::Id CollisionManager::Place(Id What, const CMatrix& Where, uint32_t Groups) { return Place(What, &Where, Groups); }

CollisionManager::Id CollisionManager::Place(Id What, const CMatrix* pWhere, uint32_t Groups)
{
    Mesh* pMesh = FindMesh(What);
    const uint32_t SetIndex = What & kIndexMask;
    const ShapeSet* pShapes = (What & kShapesBit) != 0 && SetIndex < m_ShapeSets.size() ? m_ShapeSets[SetIndex].get() : nullptr;

    if ((pMesh == nullptr && pShapes == nullptr) || (pWhere != nullptr && m_MovableCount == kMaxMovable))
    {
        return kNone;
    }

    const Id Kind = pMesh != nullptr ? kPlacedMeshBit : kPlacedShapesBit;
    const uint32_t Capacity = pMesh != nullptr ? kMaxPlacedMeshes : kMaxPlacedShapes;
    std::vector<std::unique_ptr<Instance>>& Pool = GetPool(Kind);
    const uint32_t Index = FindFree(Pool, Capacity);

    if (Index == Capacity)
    {
        return kNone;
    }

    auto New = std::make_unique<Instance>();
    New->m_Id = Index | Kind | (pWhere != nullptr ? kMovableBit : 0);
    New->m_Groups = Groups;
    New->m_pMesh = pMesh;
    New->m_pShapes = pShapes;

    if (pWhere != nullptr)
    {
        New->m_pPlacement = std::make_unique<Placement>(Placement{ *pWhere, Invert(*pWhere) });
    }

    UpdateBounds(*New);
    New->m_pEntry = m_Grid.Add(*New, New->m_Bounds.m_Box);

    if (New->m_pEntry == nullptr)
    {
        return kNone;
    }

    m_MovableCount += pWhere != nullptr ? 1 : 0;
    Pool[Index] = std::move(New);

    return Pool[Index]->m_Id;
}

void CollisionManager::Remove(Id Placed) noexcept
{
    Instance* pThing = FindInstance(Placed);

    if (pThing == nullptr)
    {
        return;
    }

    m_Grid.Remove(*pThing->m_pEntry);
    m_MovableCount -= pThing->m_pPlacement ? 1 : 0;
    GetPool(Placed)[Placed & kIndexMask].reset();
}

void CollisionManager::SetGroups(Id Placed, uint32_t Groups) noexcept
{
    if (Instance* pThing = FindInstance(Placed))
    {
        pThing->m_Groups = Groups;
    }
}

void CollisionManager::SetOwner(Id Placed, const Owner& Whose) noexcept
{
    if (Instance* pThing = FindInstance(Placed))
    {
        pThing->m_Owner = Whose;
    }
}

void CollisionManager::Move(Id Placed, const CMatrix& Where) noexcept
{
    Instance* pThing = FindInstance(Placed);

    if (pThing == nullptr || !pThing->m_pPlacement)
    {
        return;
    }

    *pThing->m_pPlacement = { Where, Invert(Where) };
    UpdateBounds(*pThing);
    m_Grid.Move(*pThing->m_pEntry, pThing->m_Bounds.m_Box);
}

/** @brief A corner that hangs on four bones. 0x14009D410 (read). */
static CVector MoveVertex(const CgoVertexWeights& Vertex, const CMatrix* pBones) noexcept
{
    static constexpr int kInfluences = 4;
    CVector Sum;

    for (int Index = 0; Index < kInfluences; ++Index)
    {
        Sum = Sum + TransformPoint(pBones[Vertex.m_Bones[Index]], Vertex.m_Position) * Vertex.m_Weights[Index];
    }

    return Sum;
}

void CollisionManager::MoveWithBones(Id Placed, const CMatrix* pBones) noexcept
{
    Instance* pThing = FindInstance(Placed);

    if (pThing == nullptr || pThing->m_pMesh == nullptr || !pThing->m_pMesh->m_pAtRest)
    {
        return;
    }

    Mesh& Moved = *pThing->m_pMesh;
    const uint8_t* pSource = Moved.m_pAtRest->data();

    for (size_t Index = 0; Index < Moved.m_Vertices.size(); ++Index)
    {
        switch (Moved.m_Kind)
        {
        case CgoMesh::Vertices_OneBone: // 0x14009D750
            Moved.m_Vertices[Index] = TransformPoint(pBones[Moved.m_Bone], reinterpret_cast<const CVector*>(pSource)[Index]);
            break;
        case CgoMesh::Vertices_BoneEach: // 0x14009CFD0
        {
            const CgoVertexBone& Vertex = reinterpret_cast<const CgoVertexBone*>(pSource)[Index];
            Moved.m_Vertices[Index] = TransformPoint(pBones[Vertex.m_Bone], Vertex.m_Position);
            break;
        }
        default:
            Moved.m_Vertices[Index] = MoveVertex(reinterpret_cast<const CgoVertexWeights*>(pSource)[Index], pBones);
            break;
        }
    }

    Moved.m_Bounds = { MakeQuickSphere(Moved.m_Vertices), MakeAxisBox(Moved.m_Vertices), MakeTurnedBox(Moved.m_Vertices) };
    UpdateBounds(*pThing);
    m_Grid.Move(*pThing->m_pEntry, pThing->m_Bounds.m_Box);
}

bool CollisionManager::GetTriangle(Id Placed, int32_t Face, CVector& A, CVector& B, CVector& C) const noexcept
{
    const Instance* pThing = GetInstance(Placed);

    if (pThing == nullptr || pThing->m_pMesh == nullptr || Face < 0 || static_cast<size_t>(Face) >= pThing->m_pMesh->m_Triangles.size())
    {
        return false;
    }

    const Mesh& Source = *pThing->m_pMesh;
    const CgoTriangle& Triangle = Source.m_Triangles[Face];

    A = Source.m_Vertices[Triangle.m_Corners[0]];
    B = Source.m_Vertices[Triangle.m_Corners[1]];
    C = Source.m_Vertices[Triangle.m_Corners[2]];

    return true;
}

CMatrix CollisionManager::GetMatrix(Id Placed) const noexcept
{
    const Instance* pThing = GetInstance(Placed);

    return pThing != nullptr && pThing->m_pPlacement ? pThing->m_pPlacement->m_Matrix : CMatrix{};
}

/** @brief The nearest first. 0x140096660 (read). */
template <typename T>
static int CompareDistance(const void* pLeft, const void* pRight) noexcept
{
    const float Left = static_cast<const T*>(pLeft)->m_Distance;
    const float Right = static_cast<const T*>(pRight)->m_Distance;

    return Right > Left ? -1 : Left > Right ? 1 : 0;
}

/** @brief The same sort as retail's, so that things of the same distance keep the same order. */
template <typename T>
static void SortByDistance(std::vector<T>& Candidates) noexcept
{
    qsort(Candidates.data(), Candidates.size(), sizeof(T), &CompareDistance<T>);
}

template <typename TMeasure>
void CollisionManager::Select(const std::vector<PlaceGrid::Entry*>& Found, uint32_t Ignored, const TMeasure& Measure)
{
    m_MeshCandidates.clear();
    m_ShapesCandidates.clear();

    for (const PlaceGrid::Entry* pEntry : Found)
    {
        const Instance& Thing = *pEntry->m_pInstance;
        float Distance;

        if ((Thing.m_Groups & (Ignored | Instance::kSwitchedOff)) != 0 || !Measure(Thing.m_Bounds.m_Sphere, Distance))
        {
            continue;
        }

        const Placement* pPlacement = Thing.m_pPlacement.get();

        if (Thing.m_pMesh != nullptr)
        {
            m_MeshCandidates.push_back({ Distance, Thing.m_Id, pPlacement, Thing.m_pMesh->m_Triangles, Thing.m_pMesh->m_Vertices.data() });
        }
        else
        {
            const ShapeSet& Set = *Thing.m_pShapes;
            m_ShapesCandidates.push_back({ Distance, Thing.m_Id, pPlacement, Set.m_Spheres, Set.m_Capsules, Set.m_Boxes });
        }
    }

    SortByDistance(m_MeshCandidates);
    SortByDistance(m_ShapesCandidates);
}

/** @brief How far along a segment it enters a sphere; below 0 if it starts inside. 0x140096E40 (read). */
static bool MeasureSegment(const Segment& Ray, const Sphere& Ball, float& Distance) noexcept
{
    const float SquaredRadius = Ball.m_Radius * Ball.m_Radius;
    const float Nearest = Dot(Ball.m_Center - Ray.m_Origin, Ray.m_Direction);
    const float Squared = LengthSquared(Ball.m_Center - (Ray.m_Direction * Nearest + Ray.m_Origin));

    if (Squared > SquaredRadius)
    {
        return false;
    }

    const float Inside = sqrtf(SquaredRadius - Squared);
    Distance = Nearest - Inside;

    return !(Inside + Nearest < 0.0f) && !(Distance > Ray.m_Length);
}

/** @brief How far a sphere's surface is from a capsule's, below 0 if they touch. 0x140096D00 (read). */
static bool MeasureCapsule(const Capsule& Moved, const Sphere& Ball, float& Distance) noexcept
{
    const float Nearest = Smaller(Larger(Dot(Ball.m_Center - Moved.m_Origin, Moved.m_Direction), 0.0f), Moved.m_Length);
    const CVector Way = Ball.m_Center - (Moved.m_Direction * Nearest + Moved.m_Origin);

    Distance = sqrtf(LengthSquared(Way)) - Ball.m_Radius - Moved.m_Radius;

    return !(Distance > 0.0f);
}

Contact CollisionManager::Cast(const Segment& Ray, uint32_t Ignored)
{
    Select(m_Grid.Find(Ray), Ignored, [&Ray](const Sphere& Ball, float& Distance) { return MeasureSegment(Ray, Ball, Distance); });

    Contact Nearest;
    CastSegment(Ray, m_ShapesCandidates, Nearest);
    CastSegment(Ray, m_MeshCandidates, Nearest);

    return Nearest;
}

Contact CollisionManager::Touch(const Sphere& Ball, uint32_t Ignored)
{
    // Inlined in 0x140097420 (read).
    const auto Measure = [&Ball](const Sphere& Other, float& Distance)
    {
        Distance = sqrtf(LengthSquared(Other.m_Center - Ball.m_Center)) - Other.m_Radius - Ball.m_Radius;

        return Distance <= 0.0f;
    };

    Select(m_Grid.Find(Ball), Ignored, Measure);

    Contact Nearest;
    TouchSphere(Ball, m_ShapesCandidates, Nearest);
    TouchSphere(Ball, m_MeshCandidates, Nearest);

    return Nearest;
}

Contact CollisionManager::Touch(const Capsule& Moved, uint32_t Ignored)
{
    Select(m_Grid.Find(Moved), Ignored, [&Moved](const Sphere& Ball, float& Distance) { return MeasureCapsule(Moved, Ball, Distance); });

    Contact Nearest;
    TouchCapsule(Moved, m_ShapesCandidates, Nearest);
    TouchCapsule(Moved, m_MeshCandidates, Nearest);

    return Nearest;
}

} // namespace cgl::collision
