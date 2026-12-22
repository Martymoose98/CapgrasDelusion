#include "libtp/mot/CMotionManagerBase.h"

#include <algorithm>
#include <array>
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
    m_PhysicsBones.Clear();
    m_PhysicsCollision.reset();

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

    if (m_bPhysicsEnabled)
    {
        UpdatePhysics(Seconds);
    }
}

void CMotionManagerBase::SetPhysicsBones(std::span<const PbsBone> Bones, const tpMotPhyBoneCollision* Collision)
{
    m_PhysicsCollision.reset();

    if (Collision != nullptr && m_pSkeleton != nullptr)
    {
        m_PhysicsCollision.emplace(*Collision, *m_pSkeleton);
    }

    m_PhysicsBones.Bind(Bones, *this);
}

void CMotionManagerBase::RestorePose(void)
{
    if (m_pSkeleton != nullptr)
    {
        MakeLocalMatrices();
        m_bHasMatrices = false;
    }
}

void CMotionManagerBase::UpdatePhysics(float Seconds)
{
    if (!m_Local.empty())
    {
        m_PhysicsBones.Update(Seconds, *this, m_PhysicsCollision ? &*m_PhysicsCollision : nullptr);
    }
}

void CMotionManagerBase::ResetAndUpdatePhysics(void)
{
    if (!m_Local.empty())
    {
        m_PhysicsBones.ResetAndUpdate(*this, m_PhysicsCollision ? &*m_PhysicsCollision : nullptr);
    }
}

void CMotionManagerBase::SetLocalMatrices(std::span<const K_MATH::CMatrix> Matrices, const K_MATH::CMatrix& Root)
{
    m_Local.resize(m_pSkeleton != nullptr ? static_cast<size_t>(m_pSkeleton->GetBoneCount()) : 0);
    std::copy_n(Matrices.begin(), std::min(Matrices.size(), m_Local.size()), m_Local.begin());
    m_Root = Root;
    m_bHasMatrices = false;

    if (!m_Local.empty())
    {
        m_Local[0] = Root;
    }
}

K_MATH::CMatrix& CMotionManagerBase::ChangeLocalMatrix(int32_t Bone) noexcept
{
    m_bHasMatrices = false;

    return m_Local[static_cast<size_t>(Bone)];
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
 * @brief From a parent's space to the world. A bone's size moves its children away but does not make them larger, unless the skeleton says
 * so; the size of the root counts for all. 0x14083D610 and 0x140841220 (read).
 */
CMotionManagerBase::WorldBone CMotionManagerBase::MakeWorldBone(int32_t Bone, const WorldBone* Parent,
                                                                const K_MATH::CVector& RootScale) const noexcept
{
    const K_MATH::CMatrix& Local = m_Local[static_cast<size_t>(Bone)];
    const bool Removes = m_bWithScale && !m_pSkeleton->InheritsScale() ? HasScale(Local) : Bone == 0;

    WorldBone Made = { Bone > 0 ? K_MATH::ScaleAxes(Local, RootScale) : Local, Removes ? K_MATH::RemoveScale(Local) : Local };

    if (Parent != nullptr)
    {
        const K_MATH::CVector Position = K_MATH::Transform(Parent->m_Matrix, Made.m_Matrix.GetColumn(K_MATH::kTranslationColumn));

        Made.m_Turn = Parent->m_Turn * Made.m_Turn;
        Made.m_Matrix = Parent->m_Turn * Made.m_Matrix;
        Made.m_Matrix.SetColumn(K_MATH::kTranslationColumn, Position);
    }

    return Made;
}

void CMotionManagerBase::MakeMatrices(void)
{
    const K_MATH::CVector RootScale = K_MATH::GetScale(m_Root);
    std::vector<WorldBone> Bones(m_Local.size());

    m_Matrices.resize(m_Local.size());

    for (const uint8_t Bone : m_pSkeleton->GetOrder())
    {
        const int32_t Parent = m_pSkeleton->GetParent(Bone);

        Bones[Bone] = MakeWorldBone(Bone, Parent >= 0 ? &Bones[static_cast<size_t>(Parent)] : nullptr, RootScale);
        m_Matrices[Bone] = Bones[Bone].m_Matrix;
    }

    m_bHasMatrices = true;
}

K_MATH::CMatrix CMotionManagerBase::GetBoneMatrix(int32_t Bone) const noexcept
{
    if (m_bHasMatrices)
    {
        return m_Matrices[static_cast<size_t>(Bone)];
    }

    const K_MATH::CVector RootScale = K_MATH::GetScale(m_Root);
    std::array<uint8_t, Cjf::kMaxBones> Above;
    size_t Count = 0;

    for (int32_t Next = Bone; Next >= 0; Next = m_pSkeleton->GetParent(Next))
    {
        Above[Count++] = static_cast<uint8_t>(Next);
    }

    WorldBone Made = MakeWorldBone(Above[--Count], nullptr, RootScale);

    while (Count > 0)
    {
        Made = MakeWorldBone(Above[--Count], &Made, RootScale);
    }

    return Made.m_Matrix;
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
