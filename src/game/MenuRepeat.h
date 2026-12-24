#pragma once

#include <cstdint>

#include "game/MenuInput.h"

/** @brief A button that is held takes one step after the other. 0x1400828F0, and another time for the papers in 0x1404AC650 (read). */
class MenuRepeat
{
public:
    MenuRepeat(void) = default;
    MenuRepeat(float FirstWait, float NextWait) noexcept : m_FirstWait(FirstWait), m_NextWait(NextWait) {}

    void Reset(void) noexcept { m_Seconds = 0.0f; }

    /** @brief -1, 1 or 0 for none, from the bits of all the buttons that go back, and of those that go on. */
    int32_t FindStep(uint32_t Back, uint32_t On, float DeltaSeconds) noexcept
    {
        if (((Back | On) & BUTTON_PRESSED) != 0)
        {
            m_Seconds = m_FirstWait;
            return (Back & BUTTON_PRESSED) != 0 ? -1 : 1;
        }

        if (((Back | On) & BUTTON_HELD) == 0)
        {
            return 0;
        }

        m_Seconds -= DeltaSeconds;

        if (m_Seconds > 0.0f)
        {
            return 0;
        }

        m_Seconds = m_NextWait;

        return (Back & BUTTON_HELD) != 0 ? -1 : 1;
    }

private:
    float m_FirstWait = 0.2f;
    float m_NextWait = 0.09f;
    float m_Seconds = 0.0f; // until the next step
};
