#pragma once

#include <array>
#include <cstdint>

#include "libtp/effect_lib/CEffect.h"
#include "libtp/math/KMath.h"

/**
 * @brief The stripe that a blade draws: an effect whose particles have two edges (CEffectTwoPointTraceParts), and which is told in every
 * frame where the two ends of the blade are, with a curve between the frames. 0x1406A8E10 and 0x1406AA100 (read), without type information;
 * the name is ours. Enemies, companions and scripts have some.
 */
class BladeTrail
{
public:
    /** @brief One end of the blade and the other one. */
    struct Cut
    {
        tp::K_MATH::CVector m_First;
        tp::K_MATH::CVector m_Second;
    };

    static constexpr int32_t kStepsBetween = 16; // points of the curve between two frames, with its ends

    /** @brief A curve through four points, between the second and the third. 0x1406A50A0 (read). @param Share of the way, 0 to 1 */
    static tp::K_MATH::CVector GetOnCurve(const std::array<tp::K_MATH::CVector, 4>& Points, float Share) noexcept;

    /** @brief Where something goes on to that turns as it did before. In 0x1406AA100 (read). */
    static tp::K_MATH::CVector GuessNext(const tp::K_MATH::CVector& First, const tp::K_MATH::CVector& Second,
                                         const tp::K_MATH::CVector& Third) noexcept;

    /** @brief The effect draws from now on. */
    void Begin(tp::effect_lib::CEffectHandle Effect) noexcept;

    /** @brief A picture later. Retail adds one cut in each; ours one for each 1/60 s, so that the stripe is as long at any frame rate. */
    void Add(const Cut& New, float Seconds);

private:
    void AddFrame(const Cut& New);

    tp::effect_lib::CEffectHandle m_Effect; // +0x04
    std::array<Cut, 3> m_Cuts;              // +0x10 and +0x70, the oldest first
    int32_t m_Count = 0;
    Cut m_Last;                             // of the last picture
    float m_SecondsSince = 0.0f;            // since the last cut that was added
};
