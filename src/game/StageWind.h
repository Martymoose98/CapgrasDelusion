#pragma once

#include "libtp/math/KMath.h"

/**
 * @brief The wind that blows now: that of the area, a little to all sides in every frame, and every half a minute or so stronger or weaker.
 * In retail an object without type information at 0x141208020, whose vector has a place in the renderer; the name is ours.
 */
class StageWind
{
public:
    static StageWind& GetInstance(void);

    /** @brief One frame. 0x1403C15C0 (read). */
    void Update(float Seconds) noexcept;

    /** @brief No wind until the next frame. Ours, for the end of a map. */
    void Clear(void) noexcept { *this = {}; }

    /** @brief All of it, which particles take. The end of 0x1403C15C0 (read) hands it to CEffectMan. */
    const tp::K_MATH::CVector& GetWind(void) const noexcept { return m_Wind; }

    /** @brief What it does to swinging bones at a place. 0x1403C1850 with 0x14081B7D0 (read), but for winds that blow out of a point. */
    tp::K_MATH::CVector GetWindAt(const tp::K_MATH::CVector& Place) const noexcept;

private:
    tp::K_MATH::CVector m_Wind;
    float m_Gust = 1.0f; // 0x141208068
};
