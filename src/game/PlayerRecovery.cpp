#include "game/PlayerRecovery.h"

#include <algorithm>
#include <cmath>

#include "game/CPlayerParam.h"
#include "game/GameDifficult.h"
#include "game/StatusSpec.h"

namespace snow
{

/** @brief A second: the less there is, the faster it comes. */
static float GetRate(const StatusRecovery& Spec, float Share) noexcept
{
    return powf(std::max(Spec.m_Upper - Share, 0.0f), Spec.m_Exponent) * Spec.m_Rate;
}

/** @brief Whether the pause is over; else it goes on. */
static bool IsPauseOver(PlayerRecovery::Gauge& Which, float Pause, float Seconds) noexcept
{
    if (Which.m_Seconds >= Pause)
    {
        return true;
    }

    Which.m_Seconds += Seconds;

    return false;
}

/** @brief How many whole ones have come together. */
static int32_t Take(PlayerRecovery::Gauge& Which, float Amount) noexcept
{
    Which.m_Carry += Amount;

    if (Which.m_Carry < 1.0f)
    {
        return 0;
    }

    const auto Whole = static_cast<int32_t>(Which.m_Carry);
    Which.m_Carry -= static_cast<float>(Whole);

    return Whole;
}

static float GetShare(int32_t Value, int32_t Most) noexcept { return static_cast<float>(Value) / static_cast<float>(Most); }

/** @brief Not built: the words on weapons that let magic come back faster (0x1403C37E0). */
void PlayerRecovery::Update(float Seconds, CPlayerParam& Numbers, const StatusSpecLevel& Level, bool IsAble, bool IsMagicFree) noexcept
{
    if (IsAble)
    {
        if (!m_Life.m_bComesBack)
        {
            m_Life.m_Seconds = 0.0f;
        }
        else if (IsPauseOver(m_Life, Level.m_LifeRecovery.m_Pause, Seconds))
        {
            const float Rate = std::max(GetRate(Level.m_LifeRecovery, GetShare(Numbers.GetLife(), Numbers.GetMaxLife())),
                                        Level.m_LifeRecovery.m_LeastRate);

            if (const int32_t Whole = Take(m_Life, Rate * Seconds); Whole > 0)
            {
                Numbers.SetLife(Numbers.GetLife() + Whole);
            }
        }

        if (!m_Magic.m_bComesBack || !IsMagicFree)
        {
            m_Magic.m_Seconds = 0.0f;
        }
        else if (IsPauseOver(m_Magic, Level.m_MagicRecovery.m_Pause, Seconds))
        {
            const float Rate = GetRate(Level.m_MagicRecovery, Numbers.GetMagic() / Numbers.GetMaxMagic()) *
                               GameDifficult::GetInstance().Get().m_MagicRecovery;
            Numbers.SetMagic(std::max(Rate, Level.m_MagicRecovery.m_LeastRate) * Seconds + Numbers.GetMagic());
        }

        if (!m_Guard.m_bComesBack)
        {
            m_Guard.m_Seconds = 0.0f;
        }
        else if (IsPauseOver(m_Guard, Level.m_GuardRecovery.m_Pause, Seconds))
        {
            // Retail takes the least of the magic here, too; the guard's own number beside it is never read.
            const float Rate = std::max(GetRate(Level.m_GuardRecovery, GetShare(Numbers.GetGuard(), Numbers.GetMaxGuard())),
                                        Level.m_MagicRecovery.m_LeastRate);

            if (const int32_t Whole = Take(m_Guard, Rate * Seconds); Whole > 0)
            {
                Numbers.SetGuard(Numbers.GetGuard() + Whole);
            }
        }
    }

    // The most may have become less.
    Numbers.SetLife(Numbers.GetLife());
    Numbers.SetMagic(Numbers.GetMagic());
    Numbers.SetGuard(Numbers.GetGuard());

    if (m_bIsSpent && Numbers.GetMagic() / Numbers.GetMaxMagic() >= Level.m_MagicShareAfterSpent)
    {
        m_bIsSpent = false;
    }
}

} // namespace snow
