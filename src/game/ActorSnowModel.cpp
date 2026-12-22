#include "game/ActorSnowModel.h"

#include <cstring>

using tp::mot::MotionChannel;
using tp::mot::MotionPlayer;

namespace snow
{

/** @brief What follows the character's name in that of a motion. */
static const char* GetEndOf(const char* Name) noexcept
{
    const char* const pMark = strchr(Name, '_');

    return pMark != nullptr ? pMark : Name;
}

bool ActorSnowModel::PlayMotion(const char* Name, bool Loops, bool OnlyIfOther, float BlendFrames, float StartFrame)
{
    static constexpr float kSecondsPerFrame = 1.0f / kFramesPerSecond;

    m_NextMotion.reset();
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);

    if (pChannel == nullptr || Name == nullptr)
    {
        return false;
    }

    const tp::mot::MotionPackages& Motions = GetMotion().GetMotions();

    for (int32_t Index = 0; Index < Motions.GetCount(); ++Index)
    {
        const std::string Known = Motions.GetName(Index);

        if (Known.empty() || (_stricmp(Name, Known.c_str()) != 0 && _stricmp(GetEndOf(Name), GetEndOf(Known.c_str())) != 0))
        {
            continue;
        }

        if (const MotionPlayer* const pNow = pChannel->GetCurrent(); OnlyIfOther && pNow != nullptr && pNow->GetMotion() == Index)
        {
            return true;
        }

        tp::mot::MotionOrder Order;
        Order.m_Motion = Index;
        Order.m_BlendTime = BlendFrames * kSecondsPerFrame;
        Order.m_bLoops = Loops || Motions.Get(Index).Loops();
        Order.m_Frame = StartFrame;

        return Play(0, Order);
    }

    return false;
}

void ActorSnowModel::QueueMotion(const char* Name, float BlendFrames, float BlendCurve)
{
    m_NextMotion = QueuedMotion{ Name, BlendFrames, BlendCurve };
}

void ActorSnowModel::PlayQueuedMotion(void)
{
    if (!m_NextMotion || !HasMotionEnded())
    {
        return;
    }

    const QueuedMotion Next = *m_NextMotion;
    PlayMotion(Next.m_Name.c_str(), true, false, Next.m_BlendFrames, 0.0f);
    SetMotionSpeed(1.0f);

    // For the motions after this one.
    if (MotionChannel* const pChannel = GetMotion().GetChannel(0))
    {
        pChannel->SetFadeCurve(Next.m_BlendCurve);
    }
}

void ActorSnowModel::SetMotionSpeed(float Speed) noexcept
{
    if (MotionChannel* const pChannel = GetMotion().GetChannel(0))
    {
        pChannel->SetSpeed(Speed);
    }
}

bool ActorSnowModel::HasMotionEnded(void) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);

    return pChannel != nullptr && pChannel->HasEnded();
}

bool ActorSnowModel::IsMotionAt(float Frame) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr && (pPlayer->GetFrame() >= Frame || pChannel->HasEnded());
}

bool ActorSnowModel::IsMotionLooping(void) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr && pPlayer->IsLooping();
}

float ActorSnowModel::GetMotionFrame(void) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetFrame() : 0.0f;
}

} // namespace snow
