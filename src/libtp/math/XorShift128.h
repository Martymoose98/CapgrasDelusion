#pragma once

#include <cstdint>

namespace tp::math
{

/**
 * @brief Numbers that look like chance and are always the same ones: Marsaglia's xorshift with 128 bits. The name is ours, retail has none.
 * Each thing that needs chance has one of its own, and all begin with the same state (0x1407B44E0, read).
 */
class XorShift128
{
public:
    /** @brief From 0 to Greatest, both included. 0x1407B4500 (read). */
    float GetFloat(float Greatest) noexcept { return GetPart() * Greatest; }

    /** @brief From Least to Greatest, both included. 0x1407B4560 (read). */
    float GetFloat(float Least, float Greatest) noexcept { return GetPart() * (Greatest - Least) + Least; }

private:
    float GetPart(void) noexcept
    {
        static constexpr uint32_t kSteps = 1 << 24; // as many as a float has bits
        static constexpr float kStepSize = 1.0f / static_cast<float>(kSteps);

        return static_cast<float>(Advance() % (kSteps + 1)) * kStepSize;
    }

    uint32_t Advance(void) noexcept
    {
        const uint32_t First = m_State[0] ^ (m_State[0] << 11);
        const uint32_t Last = m_State[3];

        m_State[0] = m_State[1];
        m_State[1] = m_State[2];
        m_State[2] = Last;
        m_State[3] = Last ^ (Last >> 19) ^ First ^ (First >> 8);

        return m_State[3];
    }

    uint32_t m_State[4] = { 0x7F8B264A, 0x79713E99, 0x5A5509FB, 0xE3B9B9A6 };
};

} // namespace tp::math
