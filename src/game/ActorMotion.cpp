#include "game/ActorMotion.h"

#include <cstring>
#include <string>

#include "game/MotionBinder.h"
#include "game/ResCJFS.h"
#include "game/ResKpk.h"
#include "libtp/mot/CjfBinder.h"
#include "libtp/mot/ResCJF.h"
#include "libtp/mot/ResMotionPack.h"

using tp::K_MATH::CMatrix;
using tp::mot::Cjf;
using tp::mot::MotionChannel;
using tp::res::Kpk;

struct ActorMotion::Parts
{
    const Cjf* m_pSkeleton = nullptr;    // .cjf
    const Cjf* m_pOldSkeleton = nullptr; // .cjfs, or without one that of the .mdvl
    std::vector<Kpk> m_Motions;          // .cmfl
    std::vector<Kpk> m_OldMotions;       // the .mdvl's own first, then those of .cmpl files
};

void ActorMotion::Collect(const tp::res::ResourcePack& Pack, Parts& Found)
{
    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        if (const auto* pSkeleton = dynamic_cast<const tp::mot::ResCJF*>(File.get()))
        {
            Found.m_pSkeleton = &pSkeleton->GetSkeleton();
        }
        else if (const auto* pOldSkeleton = dynamic_cast<const ResCJFS*>(File.get()))
        {
            Found.m_pOldSkeleton = &pOldSkeleton->GetSkeleton();
        }
        else if (const auto* pMotions = dynamic_cast<const tp::mot::ResMotionPack*>(File.get()))
        {
            Found.m_Motions.push_back(pMotions->GetPackage());
        }
        else if (const auto* pOldMotions = dynamic_cast<const ResCMPL*>(File.get()))
        {
            Found.m_OldMotions.push_back(pOldMotions->GetFile());
        }
        else if (const auto* pModel = dynamic_cast<const ResMDVL*>(File.get()))
        {
            const Kpk MotionPart(pModel->GetFile().GetBytes(MdvlPart_Motion));
            m_ModelSkeleton = Cjf(MotionPart.GetBytes(MdvlMotionPart_Skeleton));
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

bool ActorMotion::Create(const tp::res::ResourcePack& Pack, int32_t ChannelCount, int32_t PlayersPerChannel)
{
    m_Binder.reset();
    m_Manager.reset();
    m_OldManager.reset();
    m_ModelSkeleton = {};

    Parts Found;
    Collect(Pack, Found);

    // What plays on a channel over the lowest is a difference: it comes on top of what is below. 0x140045A80 and 0x1400EC840 (read).
    const auto SetUp = [&](auto& Manager, const Cjf* pSkeleton, const std::vector<Kpk>& Packages)
    {
        for (int32_t Channel = 0; Channel < ChannelCount; ++Channel)
        {
            Manager.AddChannel(PlayersPerChannel, Channel == 0 ? MotionChannel::Mode::Replace : MotionChannel::Mode::Difference);
        }

        Manager.SetSkeleton(pSkeleton);

        for (const Kpk& Package : Packages)
        {
            Manager.AddMotions(Package);
        }
    };

    // Some models have both skeletons. The new one counts only without a model of the older engine, a .mdvl: 0x1403D05D0 (read).
    if (Found.m_pSkeleton != nullptr && !m_ModelSkeleton.IsValid())
    {
        m_Manager = std::make_unique<tp::mot::CMotionManagerBase>();
        SetUp(*m_Manager, Found.m_pSkeleton, Found.m_Motions);
        m_Binder = std::make_unique<tp::mot::CjfBinder>(*m_Manager);
    }
    else if (Found.m_pOldSkeleton != nullptr || m_ModelSkeleton.IsValid())
    {
        // One table for the motions of the model and of all files that come with it, whatever their kind (0x1403F9950, read).
        Found.m_OldMotions.insert(Found.m_OldMotions.end(), Found.m_Motions.begin(), Found.m_Motions.end());
        m_OldManager = std::make_unique<CModelMotionManager>();
        SetUp(*m_OldManager, Found.m_pOldSkeleton != nullptr ? Found.m_pOldSkeleton : &m_ModelSkeleton, Found.m_OldMotions);
        m_Binder = std::make_unique<MotionBinder>(*m_OldManager);
    }

    return IsCreated();
}

bool ActorMotion::AddMotions(const tp::res::ResourcePack& Pack)
{
    bool HasSome = false;

    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        // The two kinds of files have the same in them, and either manager takes both.
        const auto* const pMotions = dynamic_cast<const tp::mot::ResMotionPack*>(File.get());
        const auto* const pOldMotions = dynamic_cast<const ResCMPL*>(File.get());

        if (pMotions == nullptr && pOldMotions == nullptr)
        {
            continue;
        }

        const Kpk Package = pMotions != nullptr ? pMotions->GetPackage() : pOldMotions->GetFile();
        HasSome |= AddMotions(Package);
    }

    return HasSome;
}

bool ActorMotion::AddMotions(const Kpk& Package)
{
    return m_Manager ? m_Manager->AddMotions(Package) : m_OldManager && m_OldManager->AddMotions(Package);
}

void ActorMotion::UseSizes(void) noexcept
{
    if (m_OldManager)
    {
        m_OldManager->SetWithScale(true);
    }
}

bool ActorMotion::KeepFirstMotions(int32_t Packages) noexcept
{
    if (!IsCreated())
    {
        return false;
    }

    m_Manager ? m_Manager->KeepFirstMotions(Packages) : m_OldManager->KeepFirstMotions(Packages);

    const int32_t Left = GetMotions().GetCount();
    bool HasStopped = false;

    for (int32_t Channel = 0; GetChannel(Channel) != nullptr; ++Channel)
    {
        HasStopped |= GetChannel(Channel)->StopFrom(Left) && Channel == 0;
    }

    return HasStopped;
}

const tp::mot::MotionPackages& ActorMotion::GetMotions(void) const noexcept
{
    static const tp::mot::MotionPackages kNone;

    return m_Manager ? m_Manager->GetMotions() : m_OldManager ? m_OldManager->GetMotions() : kNone;
}

tp::K_MATH::CMatrix ActorMotion::GetEndMatrix(int32_t Motion) const noexcept
{
    const tp::mot::Cmf Data = GetMotions().Get(Motion);
    const float Last = static_cast<float>(std::max(Data.GetFrameCount() - 1, 0));

    return Data.IsValid() ? Data.GetRoot(Last, IsNew() ? tp::mot::Engine::Libtp : tp::mot::Engine::Older) : tp::K_MATH::CMatrix();
}

const MotionChannel* ActorMotion::GetChannel(int32_t Channel) const noexcept
{
    return m_Manager ? m_Manager->GetChannel(Channel) : m_OldManager ? m_OldManager->GetChannel(Channel) : nullptr;
}

MotionChannel* ActorMotion::GetChannel(int32_t Channel) noexcept
{
    return m_Manager ? m_Manager->GetChannel(Channel) : m_OldManager ? m_OldManager->GetChannel(Channel) : nullptr;
}

bool ActorMotion::Play(int32_t Channel, const tp::mot::MotionOrder& Order)
{
    return m_Manager ? m_Manager->Play(Channel, Order) : m_OldManager && m_OldManager->Play(Channel, Order);
}

void ActorMotion::SetBelowBoneMoved(int32_t Channel, const char* BoneName, bool Moves) noexcept
{
    MotionChannel* const pChannel = GetChannel(Channel);
    const Cjf* const pSkeleton = GetSkeleton();
    const int32_t Top = pSkeleton != nullptr ? pSkeleton->FindBone(BoneName) : Cjf::kNoBone;

    if (pChannel == nullptr || Top == Cjf::kNoBone)
    {
        return;
    }

    tp::mot::BoneMask Mask = pChannel->GetMask();

    for (int32_t Bone = 0; Bone < pSkeleton->GetBoneCount(); ++Bone)
    {
        int32_t Above = pSkeleton->GetParent(Bone);

        while (Above != Cjf::kNoBone && Above != Top)
        {
            Above = pSkeleton->GetParent(Above);
        }

        if (Above == Top)
        {
            Mask.set(static_cast<size_t>(Bone), Moves);
        }
    }

    pChannel->SetMask(Mask);
}

void ActorMotion::StopUpperChannels(void) noexcept
{
    for (int32_t Channel = 1; MotionChannel* const pChannel = GetChannel(Channel); ++Channel)
    {
        pChannel->Stop();
    }
}

void ActorMotion::Update(float Seconds, const CMatrix& Place)
{
    if (m_Manager)
    {
        m_Manager->Update(Seconds, Place);
    }
    else if (m_OldManager)
    {
        m_OldManager->Update(Seconds, Place);
    }
}

void ActorMotion::MoveTo(const CMatrix& Place)
{
    if (m_Manager)
    {
        m_Manager->Update(0.0f, Place);
    }
    else if (m_OldManager)
    {
        m_OldManager->MoveTo(Place);
    }
}

const Cjf* ActorMotion::GetSkeleton(void) const noexcept
{
    return m_Manager ? m_Manager->GetSkeleton() : m_OldManager ? m_OldManager->GetSkeleton() : nullptr;
}

CMatrix ActorMotion::GetBoneMatrix(int32_t Bone) const noexcept
{
    return m_Manager ? m_Manager->GetBoneMatrix(Bone) : m_OldManager ? m_OldManager->GetBoneMatrix(Bone) : CMatrix();
}

CMatrix* ActorMotion::ChangeLocalMatrix(int32_t Bone) noexcept
{
    const size_t Count = m_Manager ? m_Manager->GetLocalMatrices().size() : m_OldManager ? m_OldManager->GetLocalMatrices().size() : 0;

    if (Bone < 0 || static_cast<size_t>(Bone) >= Count)
    {
        return nullptr;
    }

    return m_Manager ? &m_Manager->ChangeLocalMatrix(Bone) : &m_OldManager->ChangeLocalMatrix(Bone);
}

CMatrix ActorMotion::GetRootStep(int32_t Channel) const noexcept
{
    return m_Manager ? m_Manager->GetRootStep(Channel) : m_OldManager ? m_OldManager->GetRootStep(Channel) : CMatrix();
}

std::vector<CMatrix> ActorMotion::GetSkinMatrices(void)
{
    return m_Manager ? m_Manager->GetSkinMatrices() : m_OldManager ? m_OldManager->GetSkinMatrices() : std::vector<CMatrix>();
}

int32_t ActorMotion::Find(std::string_view Name) const
{
    static constexpr char kMark = '_';
    const tp::mot::MotionPackages& Motions = GetMotions();
    const bool IsEnd = Name.starts_with(kMark);

    if (Name.empty())
    {
        return tp::mot::MotionPackages::kNoMotion;
    }

    for (int32_t Index = 0; Index < Motions.GetCount(); ++Index)
    {
        const std::string Whole = Motions.GetName(Index);
        const size_t Mark = IsEnd ? Whole.find(kMark) : 0;

        if (Mark != std::string::npos && Whole.size() - Mark == Name.size() &&
            _strnicmp(Whole.data() + Mark, Name.data(), Name.size()) == 0)
        {
            return Index;
        }
    }

    return tp::mot::MotionPackages::kNoMotion;
}
