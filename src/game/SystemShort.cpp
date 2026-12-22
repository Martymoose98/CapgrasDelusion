#include "game/SystemShort.h"

#include <algorithm>
#include <utility>

void SystemShortRootSequence::Start(std::vector<QuickRow> Rows)
{
    m_Rows = std::move(Rows);
    m_State = State::Opens;
    m_Cursor = 0;
    m_First = 0;
    m_SecondsToRepeat = 0.0f;

    // It begins at the weapon in the hand.
    const auto InHand = std::ranges::find(m_Rows, true, &QuickRow::m_bIsInHand);
    m_View.Open();
    Move(InHand != m_Rows.end() ? static_cast<int32_t>(InHand - m_Rows.begin()) : 0);
}

void SystemShortRootSequence::Move(int32_t Cursor)
{
    if (m_Rows.empty())
    {
        return;
    }

    const auto Count = static_cast<int32_t>(m_Rows.size());
    m_Cursor = (Cursor + Count) % Count;
    m_First = std::clamp(m_First, std::max(m_Cursor - SystemShortView::kRows + 1, 0), m_Cursor);
    m_View.ShowRows(m_Rows, m_First);
    m_View.ShowCursor(m_Cursor - m_First, m_Rows[static_cast<size_t>(m_Cursor)]);
}

int32_t SystemShortRootSequence::FindStep(const MenuInput& Input, float DeltaSeconds) noexcept
{
    static constexpr float kFirstWait = 0.4f;
    static constexpr float kNextWait = 0.08f;

    const auto GetBits = [&Input](auto... Buttons) { return Input.m_bIsActive ? static_cast<uint32_t>((Buttons | ...)) : 0u; };
    const uint32_t Up = GetBits(Input.m_PadUp, Input.m_StickUp, Input.m_KeyUp, Input.m_KeyForward);
    const uint32_t Down = GetBits(Input.m_PadDown, Input.m_StickDown, Input.m_KeyDown, Input.m_KeyBack);

    if (((Up | Down) & BUTTON_PRESSED) != 0)
    {
        m_SecondsToRepeat = kFirstWait;
        return (Up & BUTTON_PRESSED) != 0 ? -1 : 1;
    }

    if (((Up | Down) & BUTTON_HELD) == 0)
    {
        return 0;
    }

    m_SecondsToRepeat -= DeltaSeconds;

    if (m_SecondsToRepeat > 0.0f)
    {
        return 0;
    }

    m_SecondsToRepeat = kNextWait;

    return (Up & BUTTON_HELD) != 0 ? -1 : 1;
}

void SystemShortRootSequence::Close(void)
{
    m_View.Close();
    m_State = State::Closes;
}

void SystemShortRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Opens:
        m_State = m_View.IsOpened() ? State::Waits : State::Opens;
        break;

    case State::Waits:
    {
        if (Input.IsCancelPressed() || m_Rows.empty())
        {
            m_View.PlaySe(QuickSound::Done);
            Close();
            break;
        }

        const int32_t Place = Input.m_bIsActive && Input.m_bHasMouseMoved ? m_View.FindPlaceAt(Input.m_MouseX, Input.m_MouseY) : -1;
        const bool IsOnRow = Place >= 0 && m_First + Place < static_cast<int32_t>(m_Rows.size());

        if (const int32_t Step = FindStep(Input, DeltaSeconds); Step != 0 && m_Rows.size() > 1)
        {
            m_View.PlaySe(QuickSound::Step);
            Move(m_Cursor + Step);
        }
        else if (IsOnRow && m_First + Place != m_Cursor)
        {
            m_View.PlaySe(QuickSound::Step);
            Move(m_First + Place);
        }

        if (Input.IsDecidePressed() || (IsOnRow && Input.IsClicked()))
        {
            const QuickRow& Wanted = m_Rows[static_cast<size_t>(m_Cursor)];

            if (m_View.Take(Wanted))
            {
                Close();
            }
        }

        break;
    }

    case State::Closes:
        m_State = m_View.IsGone() ? State::Gone : State::Closes;
        break;

    case State::Gone:
        break;
    }
}
