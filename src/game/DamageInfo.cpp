#include "game/DamageInfo.h"

#include <cmath>

using tp::K_MATH::CVector;

/** @brief To the left or the right of the attacker, whichever is nearer. */
static CVector GetSide(const CActor& Attacker, const CVector& Between) noexcept
{
    static constexpr CVector kNoSide = { 1.0f, 0.0f, 0.0f }; // 0x140ABEBF0, for somebody who looks straight up

    // Up cross forward, with up as 0 1 0: 0x1400DFFC0 (read).
    const CVector Forward = Attacker.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const float Length = std::hypot(Forward.m_X, Forward.m_Z);
    const CVector Left = Length > 0.0f ? CVector{ Forward.m_Z / Length, 0.0f, -Forward.m_X / Length } : kNoSide;

    return tp::K_MATH::DotProduct(Between, Left) < 0.0f ? Left * -1.0f : Left;
}

CVector DamageInfo::GetPush(const CActor& Whom) const noexcept
{
    if (Has(DamageFlag_HasDirection))
    {
        return m_Direction;
    }

    const CActor* const pAttacker = CActor::Find(m_Attacker);
    CVector Way = Whom.GetWaist() - (pAttacker != nullptr ? pAttacker->GetWaist() : m_Point);

    if (pAttacker != nullptr && Has(DamageFlag_ByFacing))
    {
        Way = GetSide(*pAttacker, Way);
    }

    Way.m_Y = 0.0f;

    if (Way.m_X == 0.0f && Way.m_Z == 0.0f)
    {
        return Whom.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * -1.0f;
    }

    return tp::K_MATH::GetDirection(Way);
}
