#include "game/AutoWalk.h"

#include <cmath>
#include <utility>

#include "game/ActorPlayable.h"
#include "game/CCamera.h"

namespace snow
{

using tp::K_MATH::CVector;

static CVector WithoutHeight(const CVector& Way) noexcept { return { Way.m_X, 0.0f, Way.m_Z }; }

void AutoWalk::Begin(float Yaw, float From, Pace How, std::function<void(void)> OnDone) noexcept
{
    static constexpr float kRate = 0.12f; // of the way there in a sixtieth of a second

    *this = {};
    m_bIsOn = true;
    m_Pace = How;
    m_OnDone = std::move(OnDone);
    m_Yaw.m_Value = From;
    m_Yaw.m_Goal = Yaw;
    m_Yaw.m_Rate = kRate;
}

void AutoWalk::Start(float Yaw, float From, Pace How, std::function<void(void)> OnDone) noexcept { Begin(Yaw, From, How, std::move(OnDone)); }

void AutoWalk::StartTo(const CVector& Goal, const CVector& Now, float From, Pace How, std::function<void(void)> OnDone) noexcept
{
    Begin(From, From, How, std::move(OnDone));
    m_Begin = Now;
    m_Goal = Goal;
}

CVector AutoWalk::Update(const CVector& Now, float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;

    if (m_Goal)
    {
        m_Yaw.m_Goal = CCamera::GetYawOf(WithoutHeight(*m_Goal - Now));
    }

    m_Yaw.Step(Seconds * kFramesPerSecond);
    m_Seconds += Seconds;

    return { std::sin(m_Yaw.m_Value), 0.0f, std::cos(m_Yaw.m_Value) };
}

uint32_t AutoWalk::GetForbidden(void) const noexcept
{
    if (!m_bIsOn || m_Pace == Pace::AsUsual)
    {
        return 0;
    }

    return m_Pace == Pace::Walks ? Forbidden_Run | Forbidden_Dash : Forbidden_Dash;
}

void AutoWalk::LastUpdate(const CVector& Now)
{
    static constexpr float kLongest = 20.0f; // seconds
    static constexpr float kNear = 0.1f;     // metres

    if (!m_bIsOn)
    {
        return;
    }

    const bool IsThere = m_Goal && (tp::K_MATH::GetLength(WithoutHeight(*m_Goal - Now)) < kNear ||
                                    tp::K_MATH::DotProduct(WithoutHeight(*m_Goal - m_Begin), WithoutHeight(*m_Goal - Now)) <= 0.0f);

    if (!IsThere && m_Seconds < kLongest)
    {
        return;
    }

    // In a direction it only ends, and nobody hears of it.
    const std::function<void(void)> OnDone = m_Goal ? std::move(m_OnDone) : nullptr;
    Stop();

    if (OnDone)
    {
        OnDone();
    }
}

} // namespace snow
