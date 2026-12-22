#include "game/ButtonSelectionController.h"

static constexpr float kFirstRepeatSeconds = 0.2f; // 0x1400828F0
static constexpr float kNextRepeatSeconds = 0.09f; // 0x1400828F0

void ButtonSelectionController::Reset(int32_t Count, Orientation Direction, int32_t Selection) noexcept
{
    m_Count = Count;
    m_Orientation = Direction;
    m_Selection = Selection;
    m_RepeatTime = 0.0f;
    m_RepeatDelay = kFirstRepeatSeconds;
    SetLimits(kAllButtons, true);
}

void ButtonSelectionController::SetLimits(uint32_t UsableBits, bool GoesRound) noexcept
{
    m_UsableBits = UsableBits;
    m_bGoesRound = GoesRound;
}

/** @brief To the next button that can be chosen; without one the selection stays. */
void ButtonSelectionController::Move(int32_t Direction, bool GoesRound) noexcept
{
    if (m_Selection < 0)
    {
        m_Selection = 0;
        return;
    }

    for (int32_t Distance = 1; Distance < m_Count; ++Distance)
    {
        const int32_t Wanted = m_Selection + Direction * Distance;
        const int32_t Next = GoesRound ? (Wanted + m_Count) % m_Count : Wanted;

        if (Next < 0 || Next >= m_Count)
        {
            return;
        }

        if (IsUsable(Next))
        {
            m_Selection = Next;
            return;
        }
    }
}

void ButtonSelectionController::Update(const MenuInput& Input, int32_t Hovered, float DeltaSeconds) noexcept
{
    if (!Input.m_bIsActive || m_Count <= 0)
    {
        return;
    }

    if (m_Selection >= m_Count)
    {
        m_Selection = 0;
    }

    const bool IsVertical = m_Orientation == Orientation::Vertical;
    const uint8_t PadBack = IsVertical ? Input.m_PadUp : Input.m_PadLeft;
    const uint8_t PadOn = IsVertical ? Input.m_PadDown : Input.m_PadRight;
    const uint8_t StickBack = IsVertical ? Input.m_StickUp : Input.m_StickLeft;
    const uint8_t StickOn = IsVertical ? Input.m_StickDown : Input.m_StickRight;
    const uint8_t KeyBack = IsVertical ? Input.m_KeyUp | Input.m_KeyForward : Input.m_KeyLeft | Input.m_KeyWalkLeft;
    const uint8_t KeyOn = IsVertical ? Input.m_KeyDown | Input.m_KeyBack : Input.m_KeyRight | Input.m_KeyWalkRight;

    const bool HasStepped = Step(PadBack, -1, DeltaSeconds) || Step(PadOn, 1, DeltaSeconds) || Step(StickBack, -1, DeltaSeconds) ||
                            Step(StickOn, 1, DeltaSeconds) || Step(KeyBack, -1, DeltaSeconds) || Step(KeyOn, 1, DeltaSeconds);

    if (!HasStepped && Hovered >= 0 && Hovered < m_Count && IsUsable(Hovered))
    {
        m_Selection = Hovered;
    }
}

/**
 * @brief 0x1400828F0 (read): one step when the button goes down, which may go round the end, then again after 0.2 seconds and every
 * 0.09 seconds, which stops at the ends.
 * @return whether the button is held, which keeps the later directions from being asked.
 */
bool ButtonSelectionController::Step(uint8_t Button, int32_t Direction, float DeltaSeconds) noexcept
{
    const bool IsPressed = (Button & BUTTON_PRESSED) != 0;
    const bool IsHeld = (Button & BUTTON_HELD) != 0;

    if (IsPressed)
    {
        m_RepeatTime = 0.0f;
        m_RepeatDelay = kFirstRepeatSeconds;
        Move(Direction, m_bGoesRound);

        return IsHeld;
    }

    if (!IsHeld)
    {
        return false;
    }

    m_RepeatTime += DeltaSeconds;

    if (m_RepeatTime > m_RepeatDelay)
    {
        m_RepeatTime = 0.0f;
        m_RepeatDelay = kNextRepeatSeconds;
        Move(Direction, false);
    }

    return true;
}
