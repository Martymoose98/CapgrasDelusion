#include "game/SystemHome.h"

#include "game/UIManager.h"

using Switch = UIManager::Switch;

SystemHomeRootSequence::Offers SystemHomeRootSequence::MakeOffers(bool HasBook, bool HasItems, bool IsKaine)
{
    const UIManager& Menus = UIManager::GetInstance();
    const Offer Things = { HomeEntry::Items, HasItems && Menus.IsAllowed(Switch::Items) };

    if (IsKaine)
    {
        return { Offer{ HomeEntry::Magic, Menus.IsAllowed(Switch::Magic) },
                 { HomeEntry::Options, true },
                 { HomeEntry::Tutorials, Menus.IsAllowed(Switch::Tutorials) },
                 Things };
    }

    return { HasBook ? Offer{ HomeEntry::Magic, Menus.IsAllowed(Switch::Magic) } : Things,
             { HomeEntry::Options, true },
             { HomeEntry::Orders, Menus.IsAllowed(Switch::Orders) },
             HasBook ? Offer{ HomeEntry::Book, Menus.IsAllowed(Switch::Book) }
                     : Offer{ HomeEntry::Weapons, Menus.IsAllowed(Switch::Weapons) } };
}

void SystemHomeRootSequence::Start(const Offers& Given)
{
    m_Offers = Given;
    m_Choice.reset();
    m_State = State::Opens;
    m_View.Open();
    ShowButtons();
}

void SystemHomeRootSequence::ShowButtons(void)
{
    for (size_t Button = 0; Button < m_Offers.size(); ++Button)
    {
        m_View.SetButtonLook(static_cast<HomeButton>(Button), m_Offers[Button].m_bCanUse ? HomeLook::Normal : HomeLook::Refused);
    }
}

/** @brief In the order in which retail asks: up, left, right, down. */
std::optional<HomeButton> SystemHomeRootSequence::FindDirection(const MenuInput& Input) noexcept
{
    const auto IsPressed = [&Input](auto... Buttons) { return Input.m_bIsActive && ((Buttons | ...) & BUTTON_PRESSED) != 0; };

    if (IsPressed(Input.m_PadUp, Input.m_StickUp, Input.m_KeyUp, Input.m_KeyForward))
    {
        return HomeButton::Up;
    }

    if (IsPressed(Input.m_PadLeft, Input.m_StickLeft, Input.m_KeyLeft, Input.m_KeyWalkLeft))
    {
        return HomeButton::Left;
    }

    if (IsPressed(Input.m_PadRight, Input.m_StickRight, Input.m_KeyRight, Input.m_KeyWalkRight))
    {
        return HomeButton::Right;
    }

    if (IsPressed(Input.m_PadDown, Input.m_StickDown, Input.m_KeyDown, Input.m_KeyBack))
    {
        return HomeButton::Down;
    }

    return std::nullopt;
}

void SystemHomeRootSequence::Choose(HomeButton Button)
{
    const Offer& Wanted = m_Offers[static_cast<size_t>(Button)];

    if (!Wanted.m_bCanUse)
    {
        m_View.PlaySe(HomeSound::Refused);
        return;
    }

    const bool IsBook = Wanted.m_Entry == HomeEntry::Book;
    const bool IsOptions = Wanted.m_Entry == HomeEntry::Options;
    m_View.PlaySe(IsBook ? HomeSound::OpenBook : IsOptions ? HomeSound::OpenOptions : HomeSound::Choose);
    m_View.SetButtonLook(Button, HomeLook::Chosen);

    if (Wanted.m_Entry == HomeEntry::Magic || Wanted.m_Entry == HomeEntry::Orders)
    {
        m_View.OpenInner(Wanted.m_Entry);
        m_State = State::Inner;

        return;
    }

    m_Choice = Wanted.m_Entry;

    if (IsOptions || Wanted.m_Entry == HomeEntry::Items || Wanted.m_Entry == HomeEntry::Weapons)
    {
        m_View.HidePage();
        m_State = State::Behind;
    }
    else
    {
        Close();
    }
}

void SystemHomeRootSequence::GoOn(void)
{
    if (m_State == State::Behind)
    {
        Close();
    }
}

void SystemHomeRootSequence::Return(void)
{
    if (m_State != State::Behind)
    {
        return;
    }

    m_Choice.reset();
    m_State = State::Opens;
    m_View.ShowPage();
    ShowButtons();
}

void SystemHomeRootSequence::Close(void)
{
    m_View.Close();
    m_State = State::Closes;
}

void SystemHomeRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Opens:
        m_State = m_View.IsOpened() ? State::Waits : State::Opens;
        break;

    case State::Waits:
    {
        std::optional<HomeButton> Wanted = FindDirection(Input);

        if (!Wanted && Input.IsClicked())
        {
            Wanted = m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY);
        }

        if (Wanted)
        {
            Choose(*Wanted);
        }
        else if (Input.IsCancelPressed() || Input.IsStartPressed())
        {
            m_View.PlaySe(HomeSound::Close);
            Close();
        }

        break;
    }

    case State::Inner:
        switch (m_View.UpdateInner(Input, DeltaSeconds))
        {
        case HomePageResult::Back:
            m_State = State::Opens;
            ShowButtons();
            break;

        case HomePageResult::Closes:
            m_View.PlaySe(HomeSound::Close);
            Close();
            break;

        case HomePageResult::Stays:
            break;
        }

        break;

    case State::Closes:
        m_State = m_View.IsGone() ? State::Gone : State::Closes;
        break;

    case State::Behind:
    case State::Gone:
        break;
    }
}
