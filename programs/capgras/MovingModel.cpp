#include "MovingModel.h"

#include "capgras/Log.h"
#include "game/ResCJFS.h"
#include "game/ResKpk.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/mot/ResCJF.h"
#include "libtp/mot/ResMotionPack.h"
#include "libtp/rs/MaterialPassInitializers.h"

using tp::mot::Cjf;
using tp::mot::MotionChannel;
using tp::res::Kpk;

static constexpr int32_t kPlayersPerChannel = 3; // 0x140045A80, for characters
static constexpr float kBlendSeconds = 0.25f;

void MovingModel::Collect(const tp::res::ResourcePack& Pack, Parts& Found)
{
    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        if (dynamic_cast<const tp::gx::ResMesh*>(File.get()) != nullptr && Found.m_pMeshPack == nullptr)
        {
            Found.m_pMeshPack = &Pack;
        }
        else if (const auto* Skeleton = dynamic_cast<const tp::mot::ResCJF*>(File.get()))
        {
            Found.m_pSkeleton = &Skeleton->GetSkeleton();
        }
        else if (const auto* OldSkeleton = dynamic_cast<const ResCJFS*>(File.get()))
        {
            Found.m_pOldSkeleton = &OldSkeleton->GetSkeleton();
        }
        else if (const auto* Motions = dynamic_cast<const tp::mot::ResMotionPack*>(File.get()))
        {
            Found.m_Motions.push_back(Motions->GetPackage());
        }
        else if (const auto* OldMotions = dynamic_cast<const ResCMPL*>(File.get()))
        {
            Found.m_OldMotions.push_back(OldMotions->GetFile());
        }
        else if (const auto* Model = dynamic_cast<const ResMDVL*>(File.get()))
        {
            const Kpk MotionPart(Model->GetFile().GetBytes(MdvlPart_Motion));
            m_MdvlSkeleton = Cjf(MotionPart.GetBytes(MdvlMotionPart_Skeleton));
            Found.m_OldMotions.insert(Found.m_OldMotions.begin(), Kpk(MotionPart.GetBytes(MdvlMotionPart_Motions)));
        }
    }

    for (const tp::res::ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        if (Needed.m_Pack)
        {
            Collect(*Needed.m_Pack, Found);
        }
    }
}

const tp::mot::MotionPackages& MovingModel::GetMotions(void) const noexcept
{
    return m_Manager ? m_Manager->GetMotions() : m_OldManager->GetMotions();
}

bool MovingModel::Create(tp::rhi::Device& Device)
{
    static constexpr tp::K_MATH::CMatrix kHere;

    if (!m_Pack || !m_Pack->IsReady())
    {
        return false;
    }

    Parts Found;
    Collect(*m_Pack, Found);
    m_Mesh = std::make_unique<tp::gx::SceneMesh>();

    if (Found.m_pMeshPack == nullptr ||
        !m_Mesh->Initialize(Device, *Found.m_pMeshPack, { &kHere, 1 }, tp::gx::SceneMesh::Kind::Moving))
    {
        capgras::Log("%s has no mesh that can be drawn", m_Pack->GetName().GetText());
        m_Mesh.reset();
        return false;
    }

    if (Found.m_pSkeleton != nullptr)
    {
        m_Manager = std::make_unique<tp::mot::CMotionManagerBase>();
        m_Manager->AddChannel(kPlayersPerChannel, MotionChannel::Mode::Replace);
        m_Manager->SetSkeleton(Found.m_pSkeleton);

        for (const Kpk& Package : Found.m_Motions)
        {
            m_Manager->AddMotions(Package);
        }

        m_Binder = std::make_unique<tp::mot::CjfBinder>(*m_Manager);
    }
    else
    {
        m_OldManager = std::make_unique<CModelMotionManager>();
        m_OldManager->AddChannel(kPlayersPerChannel, MotionChannel::Mode::Replace);
        m_OldManager->SetSkeleton(Found.m_pOldSkeleton != nullptr ? Found.m_pOldSkeleton : &m_MdvlSkeleton);

        for (const Kpk& Package : Found.m_OldMotions)
        {
            m_OldManager->AddMotions(Package);
        }

        m_Binder = std::make_unique<MotionBinder>(*m_OldManager);
    }

    const bool HasAllBones = m_Binder->Bind(m_Mesh->GetHead());
    capgras::Log("%s: %s skeleton with %d bones, %zu bones of the mesh%s, %d motions", m_Pack->GetName().GetText(),
                 m_Manager ? "libtp's" : "the older engine's", m_Binder->GetBoneCount(), m_Mesh->GetHead().GetSkinBones().size(),
                 HasAllBones ? "" : ", some of them missing", GetMotions().GetCount());
    capgras::Log("draws: G-buffer %zu, transparent %zu", m_Mesh->GetPartCount(static_cast<uint32_t>(tp::rs::MaterialPass::GBuffer)),
                 m_Mesh->GetPartCount(static_cast<uint32_t>(tp::rs::MaterialPass::Transparent)));
    PlayNext();

    return true;
}

bool MovingModel::Play(int32_t Motion)
{
    static constexpr int32_t kShortest = 2;

    const int32_t Count = GetMotions().GetCount();

    for (int32_t Step = 0; Step < Count; ++Step)
    {
        const int32_t Wanted = (Motion + Step) % Count;
        const tp::mot::Cmf Data = GetMotions().Get(Wanted);

        if (!Data.IsValid() || Data.GetFrameCount() < kShortest)
        {
            continue;
        }

        tp::mot::MotionOrder Order;
        Order.m_Motion = Wanted;
        Order.m_BlendTime = m_Motion < 0 ? 0.0f : kBlendSeconds;
        Order.m_bLoops = true;
        m_Motion = Wanted;
        capgras::Log("motion %d: %s, %d frames", Wanted, Data.GetName(), static_cast<int32_t>(Data.GetFrameCount()));

        return m_Manager ? m_Manager->Play(0, Order) : m_OldManager->Play(0, Order);
    }

    return false;
}

bool MovingModel::Play(const std::string& Name)
{
    const int32_t Motion = m_Mesh ? GetMotions().Find(Name.c_str()) : tp::mot::MotionPackages::kNoMotion;

    return Motion != tp::mot::MotionPackages::kNoMotion && Play(Motion);
}

void MovingModel::Update(float Seconds, const tp::K_MATH::CMatrix& Place)
{
    if (!m_Mesh)
    {
        return;
    }

    if (m_Manager)
    {
        m_Manager->Update(Seconds, Place);
    }
    else
    {
        m_OldManager->Update(Seconds, Place);
    }

    m_Mesh->UpdateBones(*m_Binder);
}
