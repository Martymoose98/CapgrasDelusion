#pragma once

#include <cstdint>

#include "game/MenuInput.h"

/** @brief A button that is held takes one step after the other. How fast is ours. */
class MenuRepeat
{
public:
    void Reset(void) noexcept { m_Seconds = 0.0f; }

    /** @brief -1, 1 or 0 for none, from the bits of all the buttons that go back, and of those that go on. */
    int32_t FindStep(uint32_t Back, uint32_t On, float DeltaSeconds) noexcept
    {
        static constexpr float kFirstWait = 0.4f;
        static constexpr float kNextWait = 0.08f;

        if (((Back | On) & BUTTON_PRESSED) != 0)
        {
            m_Seconds = kFirstWait;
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

        m_Seconds = kNextWait;

        return (Back & BUTTON_HELD) != 0 ? -1 : 1;
    }

private:
    float m_Seconds = 0.0f; // until the next step
};
