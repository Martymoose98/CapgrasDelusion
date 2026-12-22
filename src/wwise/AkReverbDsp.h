#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** @brief What the two reverbs share: the Matrix Reverb and RoomVerb. */

/** @brief As the settings of the plug-ins have it: times 0.05, which can round otherwise than a division by 20. In 0x140A8C580 (read). */
float AkGetReverbGain(float Decibels) noexcept;

/**
 * @brief The smallest odd number from Length up that nothing up to the root of the first one divides, and that is not Previous: delay lines
 * of such lengths repeat together as late as possible. In 0x140A810A0 and 0x140A490B0 (read).
 */
uint32_t AkGetPrimeLength(uint32_t Length, uint32_t Previous = 0) noexcept;

/** @brief Numbers that look like chance and are the same every time, so a reverb always sounds alike. In 0x140A48E00 (read). */
class AkReverbRandom
{
public:
    explicit AkReverbRandom(uint32_t Seed) noexcept : m_State(Seed) {}

    /** @brief Value and up to so many percent of it more. */
    float Spread(float Value, float Percent) noexcept;

private:
    uint32_t m_State;
};

/** @brief A line that is written where it is read, so what comes out went in one length before. After DSP::DelayLine, 0x140A53B80. */
class AkReverbDelay
{
public:
    /** @brief Silent, and so many frames long. With 0 it lets everything through at once. */
    void Reset(size_t Length);

    /** @brief What comes out next. Not for a line without a length. */
    float Peek(void) const noexcept { return m_Samples[m_Position]; }

    /** @brief Puts the next sample in where the one that comes out was. Not for a line without a length. */
    void Push(float Input) noexcept
    {
        m_Samples[m_Position] = Input;
        m_Position = m_Position + 1 == m_Samples.size() ? 0 : m_Position + 1;
    }

    /** @brief A whole block, in place. 0x140A53CB0 (read). */
    void Process(std::span<float> Samples) noexcept;

    uint32_t GetLength(void) const noexcept { return static_cast<uint32_t>(m_Samples.size()); }

private:
    std::vector<float> m_Samples;
    size_t m_Position = 0;
};
