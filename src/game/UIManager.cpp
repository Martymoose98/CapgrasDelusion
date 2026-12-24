#include "game/UIManager.h"

#include <algorithm>
#include <utility>

#include "capgras/Log.h"
#include "game/CScriptMan.h"
#include "game/CTalkWindow.h"
#include "game/MapInfoWindow.h"
#include "game/MenuScreen.h"
#include "libtp/fwk/GameLoopTaskManager.h"

using tp::fwk::GameLoopTask;
using tp::fwk::GameLoopTaskManager;

static constexpr int32_t kMenuPriority = 121; // UIDrawTask's

UIManager& UIManager::GetInstance(void)
{
    static UIManager s_Instance;

    return s_Instance;
}

void UIManager::Register(Menu Number, MenuScreen& Screen) noexcept { m_Entries[static_cast<size_t>(Number)].m_pScreen = &Screen; }

void UIManager::Open(Menu Number)
{
    Entry& Wanted = m_Entries[static_cast<size_t>(Number)];

    if (Wanted.m_pScreen == nullptr)
    {
        capgras::Log("not built yet: 0x140085BA0 the menu with the number %d", static_cast<int>(Number));
        return;
    }

    if (!IsOpen(Number))
    {
        // A menu that opens over others is drawn after all of them. One of these may have opened over a menu that is gone by now.
        Wanted.m_Priority = kMenuPriority;

        for (const Entry& Other : m_Entries)
        {
            if (&Other != &Wanted && IsOpen(static_cast<Menu>(&Other - m_Entries.data())))
            {
                Wanted.m_Priority = std::min(Wanted.m_Priority, Other.m_Priority - 1);
            }
        }

        Wanted.m_bIsWanted = true;
        GameLoopTaskManager::GetInstance().Add(*Wanted.m_pScreen, Wanted.m_Priority, true, GameLoopTask::Group::Game);
    }
}

void UIManager::Close(Menu Number)
{
    Entry& Wanted = m_Entries[static_cast<size_t>(Number)];

    if (std::exchange(Wanted.m_bIsWanted, false))
    {
        GameLoopTaskManager::GetInstance().RequestFinalize(*Wanted.m_pScreen);
    }
}

bool UIManager::IsReady(Menu Number) const noexcept
{
    const MenuScreen* const pScreen = GetScreen(Number);

    return pScreen == nullptr || pScreen->IsReady();
}

bool UIManager::IsDone(Menu Number) const noexcept
{
    const MenuScreen* const pScreen = GetScreen(Number);

    return pScreen == nullptr || pScreen->IsDone();
}

bool UIManager::IsOpen(Menu Number) const noexcept
{
    const Entry& Asked = m_Entries[static_cast<size_t>(Number)];

    return Asked.m_bIsWanted || (Asked.m_pScreen != nullptr && !Asked.m_pScreen->IsClosed());
}

int32_t UIManager::CountOpen(void) const noexcept
{
    const auto IsOneOpen = [this](const Entry& One) { return IsOpen(static_cast<Menu>(&One - m_Entries.data())); };

    return static_cast<int32_t>(std::ranges::count_if(m_Entries, IsOneOpen));
}

void UIManager::HoldGame(bool IsHeld)
{
    static constexpr uint32_t kAllOfTheGame = 0x19F;

    CScriptMan& Scripts = CScriptMan::GetInstance();

    if (IsHeld && m_HoldCount++ == 0)
    {
        m_PauseBefore = Scripts.GetPause();
        Scripts.SetPause(m_PauseBefore | kAllOfTheGame);
    }
    else if (!IsHeld && m_HoldCount > 0 && --m_HoldCount == 0)
    {
        Scripts.SetPause(m_PauseBefore);
    }
}

bool UIManager::CanPlayerOpen(void) const
{
    return IsAllowed(Switch::All) && !IsAnyOpen() && CScriptMan::GetInstance().GetPause() == 0 && !CTalkWindow::GetInstance().IsOpen() &&
           !MapInfoWindow::GetInstance().IsOpen();
}
