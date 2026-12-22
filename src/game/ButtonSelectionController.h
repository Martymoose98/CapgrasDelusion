#pragma once

#include <cstdint>

#include "game/MenuInput.h"

/**
 * @brief Which button of a list is chosen, moved by the pad, the keys and the mouse. Class name from RTTI, the base of CTextSelector.
 * The title's menu has a selection of its own, which steps over switched-off buttons (0x1404EF120).
 */
class ButtonSelectionController
{
public:
    /** @brief Which directions move it: retail's numbers at +0x1C. */
    enum class Orientation : uint32_t
    {
        Vertical = 0,
        Horizontal = 1,
    };

    /** @brief 0x140082A40 (read). */
    void Reset(int32_t Count, Orientation Direction, int32_t Selection) noexcept;

    /**
     * @brief One frame: the first direction that is held counts, and without one the button under the mouse. 0x140082EE0 (read).
     * @param Hovered the button under the mouse when the mouse has moved, or -1.
     */
    void Update(const MenuInput& Input, int32_t Hovered, float DeltaSeconds) noexcept;

    int32_t GetSelection(void) const noexcept { return m_Selection; }
    void SetSelection(int32_t Value) noexcept { m_Selection = Value; }

private:
    bool Step(uint8_t Button, int32_t Direction, float DeltaSeconds) noexcept;

    int32_t m_Count = 0;                                // +0x18
    Orientation m_Orientation = Orientation::Vertical;  // +0x1C
    int32_t m_Selection = 0;                            // +0x20
    float m_RepeatTime = 0.0f;                          // +0x24
    float m_RepeatDelay = 0.0f;                         // +0x28
};
