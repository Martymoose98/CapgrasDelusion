#include "game/CActorModelBase.h"

#include <vector>

#include "capgras/Log.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::res::ResourcePack;

/** @brief The PACK with the mesh: this one or one that it needs. */
static const ResourcePack* FindMeshPack(const ResourcePack& Pack)
{
    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        if (dynamic_cast<const tp::gx::ResMesh*>(File.get()) != nullptr)
        {
            return &Pack;
        }
    }

    for (const ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        if (const ResourcePack* pFound = Needed.m_Pack ? FindMeshPack(*Needed.m_Pack) : nullptr)
        {
            return pFound;
        }
    }

    return nullptr;
}

CActorModelBase::~CActorModelBase(void) { RemoveCollision(); }

bool CActorModelBase::SetModel(tp::fnd::SharedHandle<ResourcePack> Pack)
{
    static constexpr CMatrix kHere;

    RemoveCollision();
    m_Mesh.reset();
    m_Physics.Clear();
    m_Pack = {};

    if (!Pack || !Pack->IsReady())
    {
        return false;
    }

    const bool HasSkeleton = m_Motion.Create(*Pack, m_ChannelCount, kPlayersPerChannel);
    const ResourcePack* const pMeshPack = FindMeshPack(*Pack);
    tp::gx::GxRenderSystem& Graphics = tp::gx::GxRenderSystem::GetInstance();

    if (pMeshPack != nullptr && Graphics.HasDevice())
    {
        m_Mesh = std::make_unique<tp::gx::SceneMesh>();

        if (!m_Mesh->Initialize(Graphics.GetDevice(), *pMeshPack, { &kHere, 1 }, tp::gx::SceneMesh::Kind::Moving))
        {
            m_Mesh.reset();
        }
    }

    if (pMeshPack == nullptr && !HasSkeleton)
    {
        return false;
    }

    if (m_Mesh && HasSkeleton && !m_Motion.GetBinder()->Bind(m_Mesh->GetHead()))
    {
        capgras::Log("%s: some bones of the mesh are not in the skeleton", Pack->GetName().GetText());
    }

    m_Pack = std::move(Pack);
    PlaceCollision();

    // What swings is hung up in the pose at rest.
    m_Motion.Update(0.0f, GetScaledPlace());
    m_Physics.Create(*m_Pack, m_Motion);
    PrepareExecute(0.0f);

    return true;
}

bool CActorModelBase::Play(int32_t Channel, const tp::mot::MotionOrder& Order) { return m_Motion.Play(Channel, Order); }

/** @brief The first three places once more, in a group of their own: what asks for moving things only finds them there. */
void CActorModelBase::PlaceCollision(void)
{
    static constexpr int32_t kAgainAsMoving = 3;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const tp::res::Kpk Files = FindCollision(*m_Pack);
    PlacedCollision& Moving = m_PlacedCollision[static_cast<size_t>(CollisionGroup::Moving)];

    for (int32_t Place = 0; Place < CollisionWorld::kPlaces; ++Place)
    {
        m_CollisionMeshes[Place] = World.Load(Files.GetBytes(Place));
        World.PlaceMovable(m_CollisionMeshes[Place], static_cast<CollisionGroup>(Place), GetOwner(), m_PlacedCollision[Place]);
    }

    for (int32_t Place = 0; Place < kAgainAsMoving; ++Place)
    {
        World.PlaceMovable(m_CollisionMeshes[Place], CollisionGroup::Moving, GetOwner(), Moving);
    }
}

void CActorModelBase::RemoveCollision(void) noexcept
{
    CollisionWorld& World = CollisionWorld::GetInstance();

    for (PlacedCollision& Placed : m_PlacedCollision)
    {
        World.Remove(Placed);
    }

    for (CollisionMeshes& Meshes : m_CollisionMeshes)
    {
        World.Unload(Meshes);
    }
}

/** @brief With two bones and more the collision hangs on them, and their matrices bring it to its place. */
void CActorModelBase::MoveCollision(const CMatrix& Place)
{
    static constexpr size_t kBonesThatMove = 2;

    std::vector<CMatrix> Bones;

    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        if (Placed.m_Entries.empty())
        {
            continue;
        }

        if (Bones.empty())
        {
            Bones = m_Motion.GetSkinMatrices();
        }

        CollisionWorld& World = CollisionWorld::GetInstance();

        if (Bones.size() < kBonesThatMove)
        {
            World.Move(Placed, Place);
            continue;
        }

        World.Move(Placed, CMatrix());
        World.MoveWithBones(Placed, Bones.data());
    }
}

CMatrix CActorModelBase::GetScaledPlace(void) const noexcept
{
    CMatrix Place = tp::K_MATH::ScaleAxes(GetModelPlace(), m_ModelScale);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Place.GetColumn(tp::K_MATH::kTranslationColumn) + m_ModelOffset);

    return Place;
}

void CActorModelBase::PrepareExecute(float Seconds)
{
    m_Motion.Update(Seconds, GetScaledPlace());
    m_Physics.UpdateOld(Seconds, GetMatrix(), GetLastWay());
}

void CActorModelBase::UpdateModel(float Seconds)
{
    CActor::UpdateModel(Seconds);

    // The motion has gone on in PrepareExecute; since then the actor has moved.
    const CMatrix Place = GetScaledPlace();
    m_Motion.MoveTo(Place);
    m_Physics.UpdateNew(Seconds, GetPosition());
    MoveCollision(Place);
}

void CActorModelBase::Draw(void)
{
    if (m_Mesh && m_Motion.IsCreated())
    {
        m_Mesh->UpdateBones(*m_Motion.GetBinder());
    }
}

bool CActorModelBase::PutOnFloor(float Depth, bool Always, float Above)
{
    CollisionWorld& World = CollisionWorld::GetInstance();

    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        World.SetEnabled(Placed, false);
    }

    const bool HasFloor = CActor::PutOnFloor(Depth, Always, Above);

    for (const PlacedCollision& Placed : m_PlacedCollision)
    {
        World.SetEnabled(Placed, true);
    }

    return HasFloor;
}

void CActorModelBase::PlaceAt(const CMatrix& Matrix, bool OnFloor)
{
    static constexpr float kFar = 2.0f;   // 0x140D4F098
    static constexpr float kNear = 0.01f; // 0x140D4F030

    const CVector Before = GetPosition();
    CActor::PlaceAt(Matrix, OnFloor);
    const float Way = tp::K_MATH::GetLength(GetPosition() - Before);

    if (Way > kFar)
    {
        m_Physics.RequestReset(false);
    }

    if (Way > kNear && !m_Motion.IsNew())
    {
        PrepareExecute(0.0f);
        return;
    }

    m_Motion.MoveTo(GetScaledPlace());
}
