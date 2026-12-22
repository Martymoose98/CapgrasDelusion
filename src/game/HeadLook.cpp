#include "game/HeadLook.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "game/CActorModelBase.h"
#include "game/CEventMan.h"
#include "game/LookDirection.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static constexpr float kPitchToSide = 10.0f * kRadiansPerDegree; // 0x14112BE20, with the head turned by kSide or more
static constexpr float kSide = 40.0f * kRadiansPerDegree;        // 0x14112BE24

HeadLook::HeadLook(void) noexcept : m_Yaw(kRate), m_Pitch(kRate)
{
    // 0x14112BE18, for people.
    SetLimits({ .m_Yaw = 55.0f * kRadiansPerDegree,
                .m_Pitch = 50.0f * kRadiansPerDegree,
                .m_YawReach = 100.0f * kRadiansPerDegree,
                .m_PitchReach = 80.0f * kRadiansPerDegree,
                .m_bNarrows = true });
}

void HeadLook::SetLimits(const Limits& New) noexcept
{
    m_Limits = New;
    m_YawLimit.m_Value = New.m_Yaw;
    m_UpLimit.m_Value = m_DownLimit.m_Value = New.m_Pitch;
}

void HeadLook::Reset(bool AtOnce) noexcept
{
    m_Priority = Priority::None;
    m_Yaw.m_Goal = m_Pitch.m_Goal = 0.0f;

    if (AtOnce)
    {
        m_Yaw.m_Value = m_Pitch.m_Value = 0.0f;
    }
}

/** @brief 0x1400F5910 (read): what is right above or below is on no side. */
static float GetYawOf(const CVector& Direction) noexcept
{
    static constexpr float kUpright = 0.999f;

    return fabsf(Direction.m_Y) > kUpright ? 0.0f : look::GetYaw(Direction);
}

/** @brief The further to the side, the less up and down. Each frame starts the way to the limits anew, so they never quite arrive. */
void HeadLook::Narrow(float Yaw) noexcept
{
    static constexpr float kSeconds = 0.2f;
    static constexpr float kBend = 1.6f;

    if (!m_Limits.m_bNarrows)
    {
        return;
    }

    const float Pitch = std::lerp(m_Limits.m_Pitch, kPitchToSide, std::min(fabsf(Yaw) / kSide, 1.0f));

    const auto Start = [](tp::mot::CAtanNoSec<float>& Limit, float Goal)
    {
        Limit.m_Start = Limit.m_Value;
        Limit.m_Goal = Goal;
        Limit.m_Time = 0.0f;
        Limit.m_Duration = kSeconds;
        Limit.m_Bend = kBend;
    };

    Start(m_YawLimit, m_Limits.m_Yaw);
    Start(m_UpLimit, Pitch);
    Start(m_DownLimit, Pitch);
}

bool HeadLook::LookAt(const CVector& Place, Priority Rank, const CMatrix& Head, bool Always) noexcept
{
    static constexpr float kBehind = 0.75f * std::numbers::pi_v<float>; // 0x140AF4DA8

    const CVector Direction = look::GetDirection(Head, Place);
    float Yaw = GetYawOf(Direction);
    float Pitch = look::GetPitch(Direction);
    const bool IsWithin = Always || (fabsf(Yaw) <= m_Limits.m_YawReach && fabsf(Pitch) <= m_Limits.m_PitchReach);
    Yaw = std::clamp(Yaw, -m_YawLimit.m_Value, m_YawLimit.m_Value);
    Narrow(IsWithin ? Yaw : 0.0f);

    if (m_Priority > Rank)
    {
        return true;
    }

    if (!IsWithin)
    {
        return false;
    }

    const float PitchLimit = Pitch < 0.0f ? m_UpLimit.m_Value : m_DownLimit.m_Value;
    Pitch = std::clamp(Pitch, -PitchLimit, PitchLimit);

    m_Priority = Rank;
    m_Yaw.m_Goal = Yaw;
    m_Pitch.m_Goal = fabsf(Yaw) > kBehind ? -Pitch : Pitch;

    return true;
}

bool HeadLook::IsWithinReach(const CVector& Place, const CMatrix& Head, float Distance) const noexcept
{
    static constexpr float kFar = 6.0f; // 0x140AE9F6C, metres; and as far again until there is nothing left

    const float Away = tp::K_MATH::GetLength(Place - Head.GetColumn(tp::K_MATH::kTranslationColumn));

    if (Away <= 0.0f)
    {
        return false;
    }

    const CVector Direction = look::GetDirection(Head, Place);
    const float Share = Away > Distance ? 1.0f - std::min((Away - kFar) / kFar, 1.0f) : 1.0f;

    return fabsf(GetYawOf(Direction)) < m_Limits.m_YawReach * Share && fabsf(look::GetPitch(Direction)) <= m_Limits.m_PitchReach;
}

void HeadLook::Update(float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;

    m_Yaw.Step(Seconds * kFramesPerSecond);
    m_Pitch.Step(Seconds * kFramesPerSecond);
    m_YawLimit.Step(Seconds);
    m_UpLimit.Step(Seconds);
    m_DownLimit.Step(Seconds);
}

void HeadLook::SetTarget(const CActor* pOther) noexcept
{
    if (m_bIsLed)
    {
        m_Target = pOther != nullptr ? pOther->GetHandle() : CActor::Handle();
    }
}

void HeadLook::KeepLooking(float Seconds) noexcept
{
    if (CActor::Find(m_Target) != nullptr)
    {
        m_Last = std::exchange(m_Target, {});
        m_LastSeconds = Seconds;
    }
}

void HeadLook::LookAtPoint(const CVector& Place, float Rate) noexcept
{
    m_bIsLed = m_bHasPoint = true;
    m_Point = Place;
    SetRate(Rate);
}

void HeadLook::StopLookingAtPoint(void) noexcept
{
    m_bIsLed = m_bHasPoint = false;
    SetRate(kRate);
}

void HeadLook::Choose(float Seconds, const CMatrix& Head, bool SeesLast) noexcept
{
    Reset(false);

    // During a scene everybody has something else to do. 0x1403B0BC0 (read).
    if (CEventMan::GetInstance().IsRunning())
    {
        m_Target = m_Last = {};
        return;
    }

    if (m_bIsLed)
    {
        m_Last = {};
    }

    const CActor* pOther = CActor::Find(m_Last);

    if (pOther != nullptr)
    {
        m_LastSeconds -= Seconds;
        pOther = m_LastSeconds > 0.0f || SeesLast ? pOther : nullptr;
    }

    if (pOther == nullptr)
    {
        m_Last = {};
        pOther = CActor::Find(m_Target);
    }

    const Priority Rank = m_bIsLed ? Priority::Script : Priority::Seen;
    bool IsWithinReach = true;

    if (pOther != nullptr)
    {
        IsWithinReach = LookAt(pOther->GetLookPlace(), Rank, Head, m_bIsLed);
    }
    else if (m_bHasPoint)
    {
        IsWithinReach = LookAt(m_Point, Rank, Head, false);
    }

    // 0x14019C7A0 (read): what is too far to the side is forgotten, but not while something leads the head.
    if (!IsWithinReach && !m_bIsLed)
    {
        m_Target = m_Last = {};
    }
}

void HeadLook::Turn(float Seconds, CActorModelBase& Self) noexcept
{
    Update(Seconds);
    Self.TurnHead(GetYaw(), GetPitch());
}
