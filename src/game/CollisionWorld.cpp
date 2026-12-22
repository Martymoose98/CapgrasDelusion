#include "game/CollisionWorld.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "game/ResKpk.h"

using cgl::collision::CgoData;
using cgl::collision::CollisionManager;
using cgl::collision::Contact;
using cgl::collision::MeshView;
using cgl::collision::Owner;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr uint32_t kFileGroups = 0xFFFF; // 0x1403521B0: a mesh can only be in the lower ones
static constexpr int32_t kMaterialShift = 8;
static constexpr int32_t kNumberMask = 0xFF;
static constexpr int32_t kLargestGroup = 8; // 0x140351AA0

/** @brief The first resource that is a T, in the PACK itself or in those that it needs. */
template <typename T>
static const T* FindResource(const tp::res::ResourcePack& Pack)
{
    for (const std::unique_ptr<tp::res::Resource>& Resource : Pack.GetResources())
    {
        if (const auto* pFound = dynamic_cast<const T*>(Resource.get()))
        {
            return pFound;
        }
    }

    for (const tp::res::ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        if (const T* pFound = Needed.m_Pack ? FindResource<T>(*Needed.m_Pack) : nullptr)
        {
            return pFound;
        }
    }

    return nullptr;
}

tp::res::Kpk FindCollision(const tp::res::ResourcePack& Pack)
{
    if (const auto* pCollision = FindResource<ResCGOL>(Pack))
    {
        return pCollision->GetFile();
    }

    const auto* const pModel = FindResource<ResMDVL>(Pack);

    return pModel != nullptr ? tp::res::Kpk(tp::res::Kpk(pModel->GetFile().GetBytes(MdvlPart_Model)).GetBytes(MdvlModelPart_Collision))
                             : tp::res::Kpk();
}

std::span<const uint8_t> FindModelParts(const tp::res::ResourcePack& Pack)
{
    const auto* const pModel = FindResource<ResMDVL>(Pack);

    return pModel != nullptr ? tp::res::Kpk(pModel->GetFile().GetBytes(MdvlPart_Model)).GetBytes(MdvlModelPart_Parts)
                             : std::span<const uint8_t>();
}

CollisionWorld& CollisionWorld::GetInstance(void)
{
    static CollisionWorld s_Instance;

    return s_Instance;
}

CollisionMeshes CollisionWorld::Load(std::span<const uint8_t> File)
{
    const CgoData Data(File);
    CollisionMeshes Result;
    Result.m_Entries.reserve(Data.GetMeshCount());

    for (uint32_t Index = 0; Index < Data.GetMeshCount(); ++Index)
    {
        const MeshView View = Data.GetMesh(Index);
        const CollisionManager::Id Mesh = m_Manager.AddMesh(View);

        // Retail takes the part group from the file again by the place in this list, and is one off behind a mesh without triangles.
        if (Mesh != CollisionManager::kNone)
        {
            Result.m_Entries.push_back({ Mesh, View.m_PartGroup });
        }
    }

    return Result;
}

void CollisionWorld::Unload(CollisionMeshes& Meshes) noexcept
{
    for (const CollisionMeshes::Entry& Entry : Meshes.m_Entries)
    {
        m_Manager.RemoveMesh(Entry.m_Mesh);
    }

    Meshes.m_Entries.clear();
}

void CollisionWorld::PlaceFixed(const CollisionMeshes& Meshes, CollisionGroup Group, const Owner& Whose, PlacedCollision* pPlaced)
{
    for (const CollisionMeshes::Entry& Entry : Meshes.m_Entries)
    {
        const CollisionManager::Id Instance = m_Manager.Place(Entry.m_Mesh, ToMask(Group) & kFileGroups);

        if (Instance == CollisionManager::kNone)
        {
            continue;
        }

        m_Manager.SetOwner(Instance, Whose);
        m_Placed.push_back(Instance);

        if (pPlaced != nullptr && Entry.m_PartGroup != CollisionMeshes::kNoPartGroup)
        {
            pPlaced->m_Group = Group;
            pPlaced->m_Entries.push_back({ Instance, CollisionManager::kNone, Entry.m_PartGroup });
        }
    }
}

void CollisionWorld::PlaceMovable(const CollisionMeshes& Meshes, CollisionGroup Group, const Owner& Whose, PlacedCollision& Placed)
{
    Placed.m_Group = Group;

    for (const CollisionMeshes::Entry& Entry : Meshes.m_Entries)
    {
        const CollisionManager::Id OwnMesh = m_Manager.CopyMesh(Entry.m_Mesh);
        const CollisionManager::Id Instance = m_Manager.Place(OwnMesh, CMatrix{}, ToMask(Group) & kFileGroups);

        if (Instance == CollisionManager::kNone)
        {
            m_Manager.RemoveMesh(OwnMesh);

            continue;
        }

        m_Manager.SetOwner(Instance, Whose);
        m_Placed.push_back(Instance);
        Placed.m_Entries.push_back({ Instance, OwnMesh, Entry.m_PartGroup });
    }
}

/** @return false for one that is gone already. */
bool CollisionWorld::Forget(CollisionManager::Id Instance) noexcept
{
    const auto Position = std::find(m_Placed.begin(), m_Placed.end(), Instance);

    if (Position == m_Placed.end())
    {
        return false;
    }

    *Position = m_Placed.back();
    m_Placed.pop_back();
    m_Manager.Remove(Instance);

    return true;
}

void CollisionWorld::Remove(PlacedCollision& Placed) noexcept
{
    for (const PlacedCollision::Entry& Entry : Placed.m_Entries)
    {
        Forget(Entry.m_Instance);
        m_Manager.RemoveMesh(Entry.m_OwnMesh);
    }

    Placed.m_Entries.clear();
}

void CollisionWorld::RemoveAll(void) noexcept
{
    for (const CollisionManager::Id Instance : m_Placed)
    {
        m_Manager.Remove(Instance);
    }

    m_Placed.clear();
}

static uint32_t GetSwitch(const PlacedCollision& Placed, bool IsEnabled) noexcept
{
    return IsEnabled ? ToMask(Placed.m_Group) : cgl::collision::Instance::kSwitchedOff;
}

void CollisionWorld::SetEnabled(const PlacedCollision& Placed, bool IsEnabled) noexcept
{
    for (const PlacedCollision::Entry& Entry : Placed.m_Entries)
    {
        m_Manager.SetGroups(Entry.m_Instance, GetSwitch(Placed, IsEnabled));
    }
}

void CollisionWorld::SetPartGroupEnabled(const PlacedCollision& Placed, uint32_t PartGroup, bool IsEnabled) noexcept
{
    for (const PlacedCollision::Entry& Entry : Placed.m_Entries)
    {
        if (Entry.m_PartGroup == PartGroup)
        {
            m_Manager.SetGroups(Entry.m_Instance, GetSwitch(Placed, IsEnabled));
        }
    }
}

void CollisionWorld::Move(const PlacedCollision& Placed, const CMatrix& Where) noexcept
{
    for (const PlacedCollision::Entry& Entry : Placed.m_Entries)
    {
        m_Manager.Move(Entry.m_Instance, Where);
    }
}

void CollisionWorld::MoveWithBones(const PlacedCollision& Placed, const CMatrix* pBones) noexcept
{
    for (const PlacedCollision::Entry& Entry : Placed.m_Entries)
    {
        m_Manager.MoveWithBones(Entry.m_Instance, pBones);
    }
}

CollisionHit CollisionWorld::MakeHit(const Contact& Nearest) const noexcept
{
    CollisionHit Hit;

    if (!Nearest.m_bHit)
    {
        return Hit;
    }

    Hit.m_bHit = true;
    Hit.m_Point = Nearest.m_Point;
    Hit.m_Normal = Nearest.m_Normal;
    Hit.m_Material = Nearest.m_Surface >> kMaterialShift;
    Hit.m_Number = Nearest.m_Surface & kNumberMask;
    Hit.m_Instance = Nearest.m_Instance;
    Hit.m_Face = Nearest.m_Face;
    Hit.m_U = Nearest.m_Place.m_U;
    Hit.m_V = Nearest.m_Place.m_V;
    Hit.m_Rest = Nearest.m_Rest;

    if (const cgl::collision::Instance* pThing = m_Manager.GetInstance(Nearest.m_Instance))
    {
        const uint32_t Groups = pThing->m_Groups & ~cgl::collision::Instance::kSwitchedOff;

        Hit.m_Owner = pThing->m_Owner;
        Hit.m_Group = Groups != 0 ? std::min(std::countr_zero(Groups), kLargestGroup) : 0;
    }

    return Hit;
}

/** @brief The groups that a question does not want. Only the lower 16 bits are looked at. */
static uint32_t GetIgnored(uint32_t Groups) noexcept { return ~Groups & kFileGroups; }

/** @brief 0x140353640 (read). */
static bool IsFinite(const CVector& Point) noexcept
{
    return std::isfinite(Point.m_X) && std::isfinite(Point.m_Y) && std::isfinite(Point.m_Z);
}

CollisionHit CollisionWorld::CheckLine(const CVector& From, const CVector& To, uint32_t Groups)
{
    const bool IsPoint = From.m_X == To.m_X && From.m_Y == To.m_Y && From.m_Z == To.m_Z;

    if (IsPoint || !IsFinite(From) || !IsFinite(To))
    {
        return {};
    }

    return MakeHit(m_Manager.Cast(cgl::collision::MakeSegment(From, To), GetIgnored(Groups)));
}

CollisionHit CollisionWorld::CheckRay(const CVector& From, const CVector& Direction, float Length, uint32_t Groups)
{
    return CheckLine(From, Direction * Length + From, Groups);
}

CollisionHit CollisionWorld::CheckSphere(const CVector& Center, float Radius, uint32_t Groups)
{
    return MakeHit(m_Manager.Touch(cgl::collision::Sphere{ Center, Radius }, GetIgnored(Groups)));
}

CollisionHit CollisionWorld::CheckCapsule(const CVector& From, const CVector& To, float Radius, uint32_t Groups)
{
    return MakeHit(m_Manager.Touch(cgl::collision::Capsule{ cgl::collision::MakeSegment(From, To), Radius }, GetIgnored(Groups)));
}

CollisionHit CollisionWorld::CheckFloor(const CVector& Point, float Above, float Depth)
{
    const CVector From = CVector{ 0.0f, Above, 0.0f } + Point;

    return CheckLine(From, CVector{ 0.0f, -Depth, 0.0f } + From, ToMask(CollisionGroup::Floor));
}

bool CollisionWorld::GetTriangle(const CollisionHit& Hit, CVector (&Corners)[3]) const noexcept
{
    if (!m_Manager.GetTriangle(Hit.m_Instance, Hit.m_Face, Corners[0], Corners[1], Corners[2]))
    {
        return false;
    }

    const CMatrix Where = m_Manager.GetMatrix(Hit.m_Instance);

    for (CVector& Corner : Corners)
    {
        Corner = cgl::collision::TransformPoint(Where, Corner);
    }

    return true;
}

CVector CollisionWorld::GetPointNow(const CollisionHit& Hit) const noexcept
{
    if (m_Manager.GetInstance(Hit.m_Instance) == nullptr)
    {
        return Hit.m_Point;
    }

    CVector A;
    CVector B;
    CVector C;

    if (!m_Manager.GetTriangle(Hit.m_Instance, Hit.m_Face, A, B, C))
    {
        return {};
    }

    return cgl::collision::TransformPoint(m_Manager.GetMatrix(Hit.m_Instance), A * Hit.m_Rest + B * Hit.m_U + C * Hit.m_V);
}
