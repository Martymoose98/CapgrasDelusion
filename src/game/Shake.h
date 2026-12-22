#pragma once

#include <optional>

#include "libtp/math/KMath.h"

/** @brief How something shakes, as the tables say it. 24 bytes. */
struct ShakeParam
{
    float m_Seconds; // none, or fewer: until it is stopped
    float m_Speed;   // radians a second, each time between half and twice as much
    float m_Bend;    // how long it stays strong: 1 goes down evenly, more goes later
    float m_Amplitude[3];
};

static_assert(sizeof(ShakeParam) == 24);

/**
 * @brief Three sines with phases of their own, which go by chance, and an amplitude that goes down. 96 bytes; the name is ours. The camera
 * and the bodies of characters shake with it.
 */
class Shake
{
public:
    /** @brief 0x140349690 (read). One that still goes on keeps its phases. @param Strength of the amplitudes. */
    void Start(const ShakeParam& Param, float Strength) noexcept;

    /** @brief Within some seconds, or at once. In 0x14034A2B0 (read). */
    void Stop(float Seconds) noexcept;

    /** @brief 0x14015C910 (read). */
    void Reset(void) noexcept { *this = {}; }

    bool IsActive(void) const noexcept { return m_SecondsLeft > 0.0f; }

    /** @brief The sines of this frame, by the phases, and how much of the amplitude is left. */
    struct Step
    {
        tp::K_MATH::CVector m_Sines;
        float m_Strength = 0.0f;
    };

    /** @brief One frame, or nothing when it is over. In 0x140348440 and 0x14015BB40 (read), with 0x14015E5F0 for the phases. */
    std::optional<Step> Update(float Seconds) noexcept;

    const tp::K_MATH::CVector& GetAmplitude(void) const noexcept { return m_Amplitude; }

private:
    float GetFade(float Seconds) noexcept;

    tp::K_MATH::CVector m_Amplitude;
    tp::K_MATH::CVector m_Phases; // +0x0C
    float m_Sign = 1.0f;          // +0x18, by chance
    float m_Speed = 0.0f;         // +0x1C
    float m_Bend = 0.0f;          // +0x20
    float m_SecondsLeft = 0.0f;   // +0x30
    float m_Seconds = 1.0f;       // +0x3C
    float m_FadeLeft = 0.0f;      // +0x48
    float m_FadeSeconds = 1.0f;   // +0x54
    bool m_bIsEndless = false;    // +0x58
};
