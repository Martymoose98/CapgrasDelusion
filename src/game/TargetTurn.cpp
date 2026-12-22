#include "game/TargetTurn.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/ActorActionBody.h"
#include "game/CCamera.h"
#include "game/FightCommands.h"
#include "game/TargetFinder.h"

namespace snow
{

using tp::K_MATH::CVector;

static float Wrap(float Angle) noexcept
{
    return std::remainder(Angle, 2.0f * std::numbers::pi_v<float>);
}

void TargetTurn::Start(const command::RotateToActionTarget& Turn, const CActor& Self, const TargetFinder& Targets, const CVector& Stick)
{
    static constexpr float kSecondsPerFrame = 0.016666668f;

    *this = {};
    m_pTurn = &Turn;
    m_Seconds = Turn.m_Frames * kSecondsPerFrame;

    const TargetFinder::Target* const pTarget = Targets.GetBest();
    const float Length = tp::K_MATH::GetLength(Stick);

    if (Turn.m_bByStick == 0 || pTarget == nullptr || Length <= 0.0f)
    {
        return;
    }

    const float Angle = Wrap(CCamera::GetYawOf(pTarget->m_Place - Self.GetWaist()) - CCamera::GetYawOf(Stick));

    if (std::fabs(Angle) >= Targets.GetStickWinsAngle())
    {
        m_ByStick = Stick * (1.0f / Length);
    }
}

CVector TargetTurn::FindDirection(const CActor& Self, const TargetFinder& Targets) noexcept
{
    if (tp::K_MATH::GetLength(m_ByStick) > 0.0f)
    {
        return m_ByStick;
    }

    const TargetFinder::Target* const pTarget = Targets.GetBest();

    if (pTarget == nullptr || (m_bHasTarget && m_Target != pTarget->m_Actor))
    {
        Stop();

        return {};
    }

    m_bHasTarget = true;
    m_Target = pTarget->m_Actor;

    const CVector Way = pTarget->m_Place - Self.GetWaist();

    if (std::fabs(CCamera::GetPitchOf(Way)) > m_pTurn->m_Pitch ||
        (m_pTurn->m_Reach >= 0.0f && tp::K_MATH::GetLength(Way) > m_pTurn->m_Reach))
    {
        Stop();

        return {};
    }

    const CVector FromFeet = pTarget->m_Place - Self.GetPosition();

    return { FromFeet.m_X, 0.0f, FromFeet.m_Z };
}

void TargetTurn::Update(ActorActionBody& Self, const TargetFinder& Targets, float Seconds) noexcept
{
    if (m_Seconds <= 0.0f)
    {
        return;
    }

    const CVector Direction = FindDirection(Self, Targets);

    if (m_Seconds <= 0.0f)
    {
        return;
    }

    if (tp::K_MATH::GetLength(Direction) > 0.0f)
    {
        const float Step = m_pTurn->m_Speed * Seconds;
        const float Left = Wrap(CCamera::GetYawOf(Direction) - Self.GetYaw());
        Self.SetYaw(Self.GetYaw() + std::clamp(Left, -Step, Step));
    }

    m_Seconds -= Seconds;
}

} // namespace snow
