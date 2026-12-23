#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

namespace snow
{

/**
 * @brief The player walks by themselves, as if somebody held the stick: out of a map, while the picture fades. For _StartPlayerBaseActionSeek
 * and _StartPlayerBaseActionSeekDirection. Retail has it in the player, from +0x6BC10 on; the class and its name are ours.
 */
class AutoWalk
{
public:
    /** @brief The scripts' numbers. Any other does not hold the player back. */
    enum class Pace : int32_t
    {
        AsUsual = 0,
        Walks = 1,
        DoesNotDash = 2,
    };

    /** @brief In a direction, until something else happens. 0x1406B37B0 (read). @param From where the stick points, or the direction too */
    void Start(float Yaw, float From, Pace How, std::function<void(void)> OnDone) noexcept;

    /** @brief To a place. 0x1406B3930 (read). */
    void StartTo(const tp::K_MATH::CVector& Goal, const tp::K_MATH::CVector& Now, float From, Pace How,
                 std::function<void(void)> OnDone) noexcept;

    /** @brief 0x1406B8D20 (read). */
    void Stop(void) noexcept { *this = {}; }

    bool IsOn(void) const noexcept { return m_bIsOn; }

    /** @brief The stick for this frame. The first half of 0x1406C9CA0 (read). */
    tp::K_MATH::CVector Update(const tp::K_MATH::CVector& Now, float Seconds) noexcept;

    /** @brief What the player may not do meanwhile, bits of Forbidden. */
    uint32_t GetForbidden(void) const noexcept;

    /** @brief After the frame: whether it is there, has gone past, or takes too long. 0x1406C9980 (read). */
    void LastUpdate(const tp::K_MATH::CVector& Now);

private:
    void Begin(float Yaw, float From, Pace How, std::function<void(void)> OnDone) noexcept;

    bool m_bIsOn = false;                      // +0x6BC10
    Pace m_Pace = Pace::AsUsual;               // +0x6BC14
    tp::K_MATH::CVector m_Begin;               // +0x6BC18
    std::optional<tp::K_MATH::CVector> m_Goal; // +0x6BC24, with +0x6BC30
    std::function<void(void)> m_OnDone;        // +0x6BC38
    float m_Seconds = 0.0f;                    // +0x6BC40
    tp::mot::CDampRad m_Yaw;                   // +0x6BC48
};

} // namespace snow
