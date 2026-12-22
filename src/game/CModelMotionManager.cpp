#include "game/CModelMotionManager.h"

#include <algorithm>

using tp::K_MATH::CMatrix;
using tp::mot::BonePose;
using tp::mot::MotionChannel;

MotionChannel* CModelMotionManager::AddChannel(int32_t PlayerCount, MotionChannel::Mode ChannelMode)
{
    if (m_Channels.size() >= static_cast<size_t>(kMaxChannels))
    {
        return nullptr;
    }

    m_Channels.push_back(std::make_unique<MotionChannel>(PlayerCount, ChannelMode, tp::mot::Engine::Older));
    m_Channels.back()->SetSkeleton(m_pSkeleton);
    m_Channels.back()->SetWithScale(m_bWithScale);

    return m_Channels.back().get();
}

MotionChannel* CModelMotionManager::GetChannel(int32_t Channel) noexcept
{
    return Channel >= 0 && static_cast<size_t>(Channel) < m_Channels.size() ? m_Channels[static_cast<size_t>(Channel)].get() : nullptr;
}

void CModelMotionManager::SetSkeleton(const tp::mot::Cjf* Skeleton)
{
    m_Motions.Clear();
    m_Local.clear();
    m_Matrices.clear();
    m_bHasMatrices = false;
    m_Root = CMatrix();
    m_pSkeleton = Skeleton;
    m_bRootMoves = false;

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->Reset();
        Channel->SetSkeleton(Skeleton);
    }

    SetWithScale(false);
}

void CModelMotionManager::SetWithScale(bool WithScale) noexcept
{
    m_bWithScale = WithScale;

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->SetWithScale(WithScale);
    }
}

bool CModelMotionManager::Play(int32_t Channel, const tp::mot::MotionOrder& Order)
{
    MotionChannel* Target = GetChannel(Channel);

    return Target != nullptr && Target->Play(m_Motions.Get(Order.m_Motion), Order);
}

void CModelMotionManager::Update(float Seconds, const CMatrix& Root)
{
    m_Root = Root;

    if (m_pSkeleton == nullptr)
    {
        return;
    }

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->Advance(Seconds);
    }

    MakePose();
    MakeLocalMatrices();
    m_bHasMatrices = false;
}

void CModelMotionManager::MoveTo(const CMatrix& Root)
{
    m_Root = Root;

    if (m_pSkeleton != nullptr && !m_Local.empty())
    {
        PlaceRoot();
    }
}

/** @brief The channels laid over each other, each where its current motion and its mask have a bone. 0x1403FEE70 (read). */
void CModelMotionManager::MakePose(void)
{
    const std::span<const BonePose> Rest = m_pSkeleton->GetRestPose();
    bool IsFirst = true;

    m_Pose.assign(Rest.begin(), Rest.end());
    m_ChannelPose.resize(Rest.size());

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        if (!Channel->IsPlaying() || Channel->GetWeight() <= 0.0f)
        {
            continue;
        }

        const tp::mot::Cmf& Motion = Channel->GetCurrentData();
        Channel->GetPose(IsFirst ? m_Pose : m_ChannelPose);

        for (size_t Bone = 0; Bone < Rest.size(); ++Bone)
        {
            const bool Moves = Motion.Moves(static_cast<int32_t>(Bone)) && Channel->GetMask()[Bone];

            if (IsFirst)
            {
                m_Pose[Bone] = Moves ? m_Pose[Bone] : Rest[Bone];
            }
            else if (Moves && Channel->GetMode() == MotionChannel::Mode::Replace)
            {
                Mix(m_Pose[Bone], m_ChannelPose[Bone], Channel->GetWeight(), m_bWithScale);
            }
            else if (Moves)
            {
                Add(m_Pose[Bone], m_ChannelPose[Bone], Channel->GetWeight(), m_bWithScale);
            }
        }

        IsFirst = false;
    }
}

void CModelMotionManager::MakeLocalMatrices(void)
{
    const bool Moves = IsMoved();
    m_Local.resize(m_Pose.size());

    // The model at rest has no sizes, even if the skeleton names some.
    for (size_t Bone = 0; Bone < m_Pose.size(); ++Bone)
    {
        m_Local[Bone] = MakeMatrix(m_Pose[Bone], Moves && m_bWithScale);
    }

    if (!m_Local.empty())
    {
        PlaceRoot();
    }
}

bool CModelMotionManager::IsMoved(void) const noexcept
{
    return std::any_of(m_Channels.begin(), m_Channels.end(),
                       [](const std::unique_ptr<MotionChannel>& Channel) { return Channel->IsPlaying(); });
}

void CModelMotionManager::PlaceRoot(void)
{
    m_Local[0] = IsMoved() && m_bRootMoves ? m_Root * MakeMatrix(m_Pose[0], false) : m_Root;
    m_bHasMatrices = false;
}

CMatrix& CModelMotionManager::ChangeLocalMatrix(int32_t Bone) noexcept
{
    m_bHasMatrices = false;

    return m_Local[static_cast<size_t>(Bone)];
}

void CModelMotionManager::RestorePose(void)
{
    if (m_pSkeleton != nullptr)
    {
        MakeLocalMatrices();
        m_bHasMatrices = false;
    }
}

CMatrix CModelMotionManager::GetBoneMatrix(int32_t Bone) const noexcept
{
    CMatrix Result = m_Local[static_cast<size_t>(Bone)];

    for (int32_t Parent = m_pSkeleton->GetParent(Bone); Parent >= 0; Parent = m_pSkeleton->GetParent(Parent))
    {
        Result = m_Local[static_cast<size_t>(Parent)] * Result;
    }

    return Result;
}

std::span<const CMatrix> CModelMotionManager::GetMatrices(void)
{
    if (m_bHasMatrices || m_Local.empty())
    {
        return m_Matrices;
    }

    m_Matrices = m_Local;

    for (const uint8_t Bone : m_pSkeleton->GetOrder())
    {
        const int32_t Parent = m_pSkeleton->GetParent(Bone);

        if (Parent >= 0)
        {
            m_Matrices[Bone] = m_Matrices[static_cast<size_t>(Parent)] * m_Local[Bone];
        }
    }

    m_bHasMatrices = true;

    return m_Matrices;
}

std::vector<CMatrix> CModelMotionManager::GetSkinMatrices(void)
{
    const std::span<const CMatrix> Matrices = GetMatrices();
    std::vector<CMatrix> Result;

    for (size_t Bone = 0; Bone < Matrices.size(); ++Bone)
    {
        Result.push_back(Matrices[Bone] * m_pSkeleton->GetInverseRestMatrix(static_cast<int32_t>(Bone)));
    }

    return Result;
}

CMatrix CModelMotionManager::GetRootStep(int32_t Channel) const noexcept
{
    if (Channel < 0 || static_cast<size_t>(Channel) >= m_Channels.size())
    {
        return CMatrix();
    }

    return tp::mot::TurnIntoWorld(m_Channels[static_cast<size_t>(Channel)]->GetRootStep(), m_Root);
}
