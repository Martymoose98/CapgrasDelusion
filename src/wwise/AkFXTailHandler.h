#pragma once

#include <algorithm>
#include <cstdint>

/**
 * @brief How long an effect goes on after its input has ended. After Wwise's class of that name; it is inlined in every effect with a sound
 * of its own, in the Matrix Reverb at 0x140A80EE4 (read).
 */
class AkFXTailHandler
{
public:
    /**
     * @brief Once per block, before it is processed.
     * @param TailLength frames from the end of the input to silence; when it grows during the tail, the rest grows with it
     * @return false when nothing is left to process
     */
    bool Advance(bool HasInput, uint32_t FrameCount, uint32_t TailLength) noexcept
    {
        if (HasInput)
        {
            m_Remaining = kInputGoesOn;

            return true;
        }

        if (m_Remaining == 0)
        {
            return false;
        }

        if (m_Remaining == kInputGoesOn)
        {
            m_Remaining = TailLength;
            m_Total = TailLength;
        }
        else if (TailLength > m_Total)
        {
            m_Remaining += TailLength - m_Total;
            m_Total = TailLength;
        }

        m_Remaining -= std::min(m_Remaining, FrameCount);

        return true;
    }

    /** @brief Whether more comes after this block. */
    bool GoesOn(void) const noexcept { return m_Remaining != 0; }

private:
    static constexpr uint32_t kInputGoesOn = ~uint32_t{ 0 };

    uint32_t m_Remaining = kInputGoesOn;
    uint32_t m_Total = 0;
};
