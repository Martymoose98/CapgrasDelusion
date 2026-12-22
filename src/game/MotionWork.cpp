#include "game/MotionWork.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "libtp/fnd/Hash.h"

namespace snow
{

using tp::mot::MotionChannel;
using tp::mot::MotionPackages;
using tp::mot::MotionPlayer;

static constexpr float kSecondsPerFrame = 1.0f / 60.0f; // 0x140D4F0D8

/** @brief The hash of what follows the first "_", that included, in small letters. */
static uint32_t HashEnd(const char* Name)
{
    const char* const pMark = strchr(Name, '_');
    std::string End = pMark != nullptr ? pMark : Name;
    std::transform(End.begin(), End.end(), End.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return tp::fnd::HashText(End.c_str());
}

void MotionWork::CollectNames(void)
{
    const MotionPackages& Motions = m_Motion.GetMotions();
    m_Names.clear();

    // Of two with the same end the later one counts.
    for (int32_t Index = 0; Index < Motions.GetCount(); ++Index)
    {
        if (const std::string Name = Motions.GetName(Index); !Name.empty())
        {
            m_Names[HashEnd(Name.c_str())] = Index;
        }
    }
}

int32_t MotionWork::Find(const char* Name) const
{
    if (Name == nullptr || *Name == '\0')
    {
        return MotionPackages::kNoMotion;
    }

    const auto Found = m_Names.find(HashEnd(Name));

    return Found != m_Names.end() ? Found->second : m_Motion.GetMotions().Find(Name);
}

bool MotionWork::Play(const char* Name, float BlendFrames, float Curve, float StartFrame)
{
    MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody);
    tp::mot::MotionOrder Order;
    Order.m_Motion = Find(Name);

    if (pChannel == nullptr || Order.m_Motion == MotionPackages::kNoMotion)
    {
        return false;
    }

    static constexpr float kEvenly = 1.0f;

    Order.m_BlendTime = BlendFrames * kSecondsPerFrame;
    Order.m_bLoops = m_Motion.GetMotions().Get(Order.m_Motion).Loops();
    Order.m_Speed = m_Speed * m_LastingSpeed;
    Order.m_Frame = StartFrame;

    pChannel->SetFadeCurve(Curve);
    const bool HasBegun = m_Motion.Play(Layer_WholeBody, Order);
    pChannel->SetFadeCurve(kEvenly);

    return HasBegun;
}

float MotionWork::GetFrame(void) const noexcept
{
    const MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetFrame() : 0.0f;
}

int32_t MotionWork::GetFrameCount(void) const noexcept
{
    const MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetData().GetFrameCount() : 0;
}

bool MotionWork::HasEnded(void) const noexcept
{
    const MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody);

    return pChannel == nullptr || pChannel->GetCurrent() == nullptr || pChannel->HasEnded();
}

bool MotionWork::IsBlending(void) const noexcept
{
    const MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr && pPlayer->IsFading();
}

void MotionWork::SetSpeed(float Speed) noexcept
{
    m_Speed = Speed;

    if (MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody))
    {
        pChannel->SetSpeed(m_Speed * m_LastingSpeed);
    }
}

void MotionWork::SetLastingSpeed(float Speed) noexcept
{
    m_LastingSpeed = Speed;
    SetSpeed(m_Speed);
}

void MotionWork::SetLoop(bool Loops) noexcept
{
    if (MotionChannel* const pChannel = m_Motion.GetChannel(Layer_WholeBody))
    {
        pChannel->SetLoop(Loops);
    }
}

} // namespace snow
