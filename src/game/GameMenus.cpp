#include "game/GameMenus.h"

#include "game/TitleScreen.h"
#include "libtp/fwk/GameLoopTaskManager.h"

static constexpr int32_t kMenuPriority = 121; // UIDrawTask's

GameMenus& GameMenus::GetInstance(void)
{
    static GameMenus s_Instance;

    return s_Instance;
}

void GameMenus::OpenTitle(TitleMenuRootSequence::StartMode Mode)
{
    if (m_pTitle != nullptr)
    {
        m_pTitle->SetStartMode(Mode);
        tp::fwk::GameLoopTaskManager::GetInstance().Add(*m_pTitle, kMenuPriority, true, tp::fwk::GameLoopTask::Group::Game);
    }
}

bool GameMenus::IsTitleReady(void) const
{
    return m_pTitle == nullptr || m_pTitle->GetMenu() != nullptr || m_pTitle->HasFailed();
}

std::optional<TitleMenuRootSequence::Result> GameMenus::GetTitleChoice(void) const
{
    if (m_pTitle == nullptr)
    {
        return TitleMenuRootSequence::Result::NewGame; // nobody can choose, so the game begins
    }

    const TitleMenuRootSequence* const pMenu = m_pTitle->GetMenu();

    return pMenu != nullptr && pMenu->IsDone() ? std::optional(pMenu->GetResult()) : std::nullopt;
}

void GameMenus::CloseTitle(void)
{
    if (m_pTitle != nullptr)
    {
        tp::fwk::GameLoopTaskManager::GetInstance().RequestFinalize(*m_pTitle);
    }
}

bool GameMenus::IsTitleClosed(void) const
{
    return m_pTitle == nullptr || m_pTitle->IsClosed();
}
