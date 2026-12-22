#include "libtp/mot/CMotionManagerBase.h"

#include <algorithm>
#include <cmath>

namespace tp::mot
{

static constexpr float kUnitTolerance = 0.001f; // 0x14083D610

MotionChannel* CMotionManagerBase::AddChannel(int32_t PlayerCount, MotionChannel::Mode ChannelMode)
{
    if (m_Channels.size() >= static_cast<size_t>(kMaxChannels))
    {
        return nullptr;
    }

    m_Channels.push_back(std::make_unique<MotionChannel>(PlayerCount, ChannelMode));
    m_Channels.back()->SetSkeleton(m_pSkeleton);
    m_Channels.back()->SetWithScale(m_bWithScale);

    return m_Channels.back().get();
}

void CMotionManagerBase::Reset(void) noexcept
{
    m_Motions.Clear();
    m_pSkeleton = nullptr;
    m_Root = K_MATH::CMatrix();
    m_Local.clear();
    m_Matrices.clear();
    m_bHasMatrices = false;
    m_bAllowsScale = true;
    m_bRootMoves = false;

    for (Waiting& Next : m_Next)
    {
        Next.m_bWaits = false;
    }

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->Reset();
    }

    SetWithScale(true);
}

void CMotionManagerBase::SetSkeleton(const Cjf* Skeleton)
{
    Reset();
    m_pSkeleton = Skeleton;

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->SetSkeleton(Skeleton);
    }
}

void CMotionManagerBase::SetWithScale(bool WithScale) noexcept
{
    m_bWithScale = WithScale;

    for (const std::unique_ptr<MotionChannel>& Channel : m_Channels)
    {
        Channel->SetWithScale(WithScale);
    }
}

void CMotionManagerBase::SetAllowsScale(bool Allows) noexcept
{
    m_bAllowsScale = Allows;
    SetWithScale(Allows);
}

MotionChannel* CMotionManagerBase::GetChannel(int32_t Channel) noexcept
{
    return Channel >= 0 && static_cast<size_t>(Channel) < m_Channels.size() ? m_Channels[static_cast<size_t>(Channel)].get() : nullptr;
}

bool CMotionManagerBase::Play(int32_t Channel, const MotionOrder& Order)
{
    MotionChannel* Target = GetChannel(Channel);

    return Target != nullptr && Target->Play(m_Motions.Get(Order.m_Motion), Order);
}

void CMotionManagerBase::PlayNext(int32_t Channel, const MotionOrder& Order) noexcept
{
    if (GetChannel(Channel) != nullptr)
    {
        m_Next[Channel] = { Order, true };
    }
}

void CMotionManagerBase::Update(float Seconds, const K_MATH::CMatrix& Root)
{
    SetWithScale(m_bAllowsScale && std::any_of(m_Channels.begin(), m_Channels.end(),
                                               [](const std::unique_ptr<MotionChannel>& Channel) { return Channel->HasScales(); }));
    m_Root = Root;

    if (m_pSkeleton == nullptr)
    {
        return;
    }

    for (int32_t Channel = 0; Seconds > 0.0f && Channel < static_cast<int32_t>(m_Channels.size()); ++Channel)
    {
        m_Channels[static_cast<size_t>(Channel)]->Advance(Seconds);

        if (m_Next[Channel].m_bWaits && m_Channels[static_cast<size_t>(Channel)]->HasEnded())
        {
            Play(Channel, m_Next[Channel].m_Order);
            m_Next[Channel].m_bWaits = false;
        }
    }

    MakePose();
    MakeLocalMatrices();
    m_bHasMatrices = false;
}

/** @brief The channels laid over each other, each where its motion and its mask have a bone. 0x140844AD0 (read). */
void CMotionManagerBase::MakePose(void)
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

        // The lowest channel gives the whole pose, whatever its mode and its weight.
        if (IsFirst)
        {
            Channel->GetPose(m_Pose);
            IsFirst = false;

            continue;
        }

        Channel->GetPose(m_ChannelPose);

        // Retail asks the first slot for the bones, even when the current motion is in another one.
        const Cmf& Motion = Channel->GetPlayers().front().GetData();

        for (size_t Bone = 0; Bone < Rest.size(); ++Bone)
        {
            if (!Motion.Moves(static_cast<int32_t>(Bone)) || !Channel->GetMask()[Bone])
            {
                continue;
            }

            if (Channel->GetMode() == MotionChannel::Mode::Replace)
            {
                Mix(m_Pose[Bone], m_ChannelPose[Bone], Channel->GetWeight(), m_bWithScale);
            }
            else
            {
                Add(m_Pose[Bone], m_ChannelPose[Bone], Channel->GetWeight(), m_bWithScale);
            }
        }
    }
}

void CMotionManagerBase::MakeLocalMatrices(void)
{
    const bool Moves = std::any_of(m_Channels.begin(), m_Channels.end(),
                                   [](const std::unique_ptr<MotionChannel>& Channel) { return Channel->HasWeightedMotion(); });

    m_Local.resize(m_Pose.size());

    // The model at rest has no sizes, even if the skeleton names some.
    for (size_t Bone = 0; Bone < m_Pose.size(); ++Bone)
    {
        m_Local[Bone] = Moves ? MakeMatrix(m_Pose[Bone], m_bWithScale) : MakeMatrix(m_pSkeleton->GetRestPose()[Bone], false);
    }

    if (!m_Local.empty())
    {
        m_Local[0] = Moves && m_bRootMoves ? m_Root * MakeMatrix(m_Pose[0], false) : m_Root;
    }
}

static bool HasScale(const K_MATH::CMatrix& Matrix) noexcept
{
    const K_MATH::CVector Scale = K_MATH::GetScale(Matrix);

    return fabsf(Scale.m_X * Scale.m_X - 1.0f) > kUnitTolerance || fabsf(Scale.m_Y * Scale.m_Y - 1.0f) > kUnitTolerance ||
           fabsf(Scale.m_Z * Scale.m_Z - 1.0f) > kUnitTolerance;
}

/**
 * @brief From the parents' spaces to the world. A bone's size moves its children away but does not make them larger, unless the skeleton
 * says so; the size of the root counts for all. 0x14083D610 and 0x140841220 (read).
 */
void CMotionManagerBase::MakeMatrices(void)
{
    const K_MATH::CVector RootScale = K_MATH::GetScale(m_Root);
    const bool RemovesScale = m_bWithScale && !m_pSkeleton->InheritsScale();
    std::vector<K_MATH::CMatrix> Turns = m_Local; // the same without the sizes that children do not take over

    m_Matrices = m_Local;

    for (size_t Bone = 0; Bone < m_Local.size(); ++Bone)
    {
        const bool Removes = RemovesScale ? HasScale(m_Local[Bone]) : Bone == 0;

        Turns[Bone] = Removes ? K_MATH::RemoveScale(m_Local[Bone]) : m_Local[Bone];
        m_Matrices[Bone] = Bone > 0 ? K_MATH::ScaleAxes(m_Local[Bone], RootScale) : m_Local[Bone];
    }

    for (const uint8_t Bone : m_pSkeleton->GetOrder())
    {
        const int32_t Parent = m_pSkeleton->GetParent(Bone);

        if (Parent < 0)
        {
            continue;
        }

        const K_MATH::CVector Place = m_Matrices[Bone].GetColumn(K_MATH::kTranslationColumn);
        const K_MATH::CVector Position = K_MATH::Transform(m_Matrices[static_cast<size_t>(Parent)], Place);

        Turns[Bone] = Turns[static_cast<size_t>(Parent)] * Turns[Bone];
        m_Matrices[Bone] = Turns[static_cast<size_t>(Parent)] * m_Matrices[Bone];
        m_Matrices[Bone].SetColumn(K_MATH::kTranslationColumn, Position);
    }

    m_bHasMatrices = true;
}

std::span<const K_MATH::CMatrix> CMotionManagerBase::GetMatrices(void)
{
    if (!m_bHasMatrices && !m_Local.empty())
    {
        MakeMatrices();
    }

    return m_Matrices;
}

std::vector<K_MATH::CMatrix> CMotionManagerBase::GetSkinMatrices(void)
{
    const std::span<const K_MATH::CMatrix> Matrices = GetMatrices();
    std::vector<K_MATH::CMatrix> Result;

    for (size_t Bone = 0; Bone < Matrices.size(); ++Bone)
    {
        Result.push_back(Matrices[Bone] * m_pSkeleton->GetInverseRestMatrix(static_cast<int32_t>(Bone)));
    }

    return Result;
}

K_MATH::CMatrix CMotionManagerBase::GetRootStep(int32_t Channel) const noexcept
{
    if (Channel < 0 || static_cast<size_t>(Channel) >= m_Channels.size())
    {
        return K_MATH::CMatrix();
    }

    return TurnIntoWorld(m_Channels[static_cast<size_t>(Channel)]->GetRootStep(), m_Root);
}

} // namespace tp::mot
