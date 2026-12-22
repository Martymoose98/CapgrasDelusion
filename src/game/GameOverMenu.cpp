#include "game/GameOverMenu.h"

static constexpr int32_t kAgain = 0;
static constexpr int32_t kTitle = 1;

void GameOverRootSequence::Start(void)
{
    static constexpr float kSeconds = 0.5f;

    m_Selection.Reset(kButtonCount, ButtonSelectionController::Orientation::Horizontal, kAgain);
    m_EnterSeconds = kSeconds;
    m_Result = Result::None;
    m_State = State::Chooses;

    for (int32_t Button = 0; Button < kButtonCount; ++Button)
    {
        m_View.SetChosen(Button, Button == kAgain);
    }
}

void GameOverRootSequence::Enter(void)
{
    m_View.PlaySe(GameOverSound::Decide);
    m_View.PlayEnter(m_Selection.GetSelection());
    m_State = State::Enters;
}

/** @brief 0x140453660 (read). Nothing takes the menu back: there is no cancelling. */
void GameOverRootSequence::Choose(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Before = m_Selection.GetSelection();
    const int32_t Hovered = Input.m_bHasMouseMoved ? m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY) : -1;
    m_Selection.Update(Input, Hovered, DeltaSeconds);
    const int32_t Chosen = m_Selection.GetSelection();

    if (Chosen != Before)
    {
        m_View.PlaySe(GameOverSound::Cursor);
        m_View.SetChosen(Before, false);
        m_View.SetChosen(Chosen, true);
    }

    const bool IsClicked = Input.IsClicked() && m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY) == Chosen;

    if (!Input.IsDecidePressed() && !Input.IsStartPressed() && !IsClicked)
    {
        return;
    }

    if (Chosen == kTitle)
    {
        m_View.OpenQuestion();
        m_State = State::Asks;
    }
    else
    {
        Enter();
    }
}

void GameOverRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Chooses:
        Choose(Input, DeltaSeconds);
        break;

    case State::Asks:
        if (m_View.IsQuestionOpen())
        {
            break;
        }

        if (m_View.HasSaidYes())
        {
            Enter();
        }
        else
        {
            m_State = State::Chooses;
        }

        break;

    case State::Enters:
        m_EnterSeconds -= DeltaSeconds;

        if (m_EnterSeconds < 0.0f)
        {
            m_View.Close();
            m_State = State::Closes;
        }

        break;

    case State::Closes:
        if (m_View.IsGone())
        {
            m_Result = m_Selection.GetSelection() == kTitle ? Result::Title : Result::Again;
            m_State = State::Done;
        }

        break;

    case State::Done:
        break;
    }
}
