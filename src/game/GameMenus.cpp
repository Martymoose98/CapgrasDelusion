#include "game/GameMenus.h"

#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/NameInputScreen.h"
#include "game/SaveMenuScreen.h"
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
        m_pTitle->UpdateSaves(GameSaveDataManager::GetInstance().GetTitleInfo());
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

uint32_t GameMenus::GetTitleDifficulty(void) const
{
    const TitleMenuRootSequence* const pMenu = m_pTitle != nullptr ? m_pTitle->GetMenu() : nullptr;
    const auto Difficulty = pMenu != nullptr ? pMenu->GetDifficulty() : TitleMenuRootSequence::Difficulty::Normal;

    return static_cast<uint32_t>(Difficulty);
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

void GameMenus::OpenNameInput(void)
{
    if (m_pName != nullptr)
    {
        tp::fwk::GameLoopTaskManager::GetInstance().Add(*m_pName, kMenuPriority, true, tp::fwk::GameLoopTask::Group::Game);
    }
}

bool GameMenus::IsNameInputDone(void) const
{
    return m_pName == nullptr || m_pName->HasFailed() || (m_pName->GetSequence() != nullptr && m_pName->GetSequence()->IsDone());
}

std::optional<std::string> GameMenus::GetName(void) const
{
    const NameInputRootSequence* const pSequence = m_pName != nullptr ? m_pName->GetSequence() : nullptr;

    if (pSequence == nullptr)
    {
        return GameProgress::GetInstance().GetData().m_PlayerName;
    }

    return !pSequence->IsCancelled() ? std::optional(pSequence->GetName()) : std::nullopt;
}

void GameMenus::CloseNameInput(void)
{
    if (m_pName != nullptr)
    {
        tp::fwk::GameLoopTaskManager::GetInstance().RequestFinalize(*m_pName);
    }
}

bool GameMenus::IsNameInputClosed(void) const
{
    return m_pName == nullptr || m_pName->IsClosed();
}

void GameMenus::OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint)
{
    if (m_pSaves != nullptr)
    {
        m_pSaves->SetPurpose(Purpose, SavePoint);
        tp::fwk::GameLoopTaskManager::GetInstance().Add(*m_pSaves, kMenuPriority, true, tp::fwk::GameLoopTask::Group::Game);
    }
}

bool GameMenus::IsSaveMenuDone(void) const
{
    return m_pSaves == nullptr || m_pSaves->IsDone();
}

int32_t GameMenus::GetSaveSlot(void) const
{
    return m_pSaves != nullptr ? m_pSaves->GetSlot() : SaveloadMenuRootSequence::kNoSlot;
}

void GameMenus::CloseSaveMenu(void)
{
    if (m_pSaves != nullptr)
    {
        tp::fwk::GameLoopTaskManager::GetInstance().RequestFinalize(*m_pSaves);
    }
}

bool GameMenus::IsSaveMenuClosed(void) const
{
    return m_pSaves == nullptr || m_pSaves->IsClosed();
}
