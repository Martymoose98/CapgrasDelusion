#include "game/GameMenus.h"

#include "capgras/Log.h"
#include "game/CSaveDataMan.h"
#include "game/CScriptMan.h"
#include "game/GameProgress.h"
#include "game/GameOverScreen.h"
#include "game/GameSaveDataManager.h"
#include "game/NameInputScreen.h"
#include "game/OptionScreen.h"
#include "game/SaveMenuScreen.h"
#include "game/ShopScreen.h"
#include "game/SystemHomeScreen.h"
#include "game/SystemSettings.h"
#include "game/SystemShortScreen.h"
#include "game/TitleScreen.h"
#include "game/UIManager.h"
#include "game/WhiteBookScreen.h"

using Menu = UIManager::Menu;

/** @brief The screen that has registered for a number; whoever does so is of that class (main.cpp). */
template <typename Screen>
static Screen* FindScreen(Menu Number)
{
    return static_cast<Screen*>(UIManager::GetInstance().GetScreen(Number));
}

static TitleScreen* FindTitle(void) { return FindScreen<TitleScreen>(Menu::Title); }
static NameInputScreen* FindName(void) { return FindScreen<NameInputScreen>(Menu::NameInput); }
static SaveMenuScreen* FindSaves(void) { return FindScreen<SaveMenuScreen>(Menu::Saveload); }
static GameOverScreen* FindGameOver(void) { return FindScreen<GameOverScreen>(Menu::GameOver); }

GameMenus& GameMenus::GetInstance(void)
{
    static GameMenus s_Instance;

    return s_Instance;
}

void GameMenus::OpenTitle(TitleMenuRootSequence::StartMode Mode)
{
    TitleScreen* const pTitle = FindTitle();

    if (pTitle != nullptr)
    {
        pTitle->SetStartMode(Mode);
        pTitle->UpdateSaves(GameSaveDataManager::GetInstance().GetTitleInfo());
    }

    UIManager::GetInstance().Open(Menu::Title);
}

bool GameMenus::IsTitleReady(void) const
{
    return UIManager::GetInstance().IsReady(Menu::Title);
}

std::optional<TitleMenuRootSequence::Result> GameMenus::GetTitleChoice(void) const
{
    TitleScreen* const pTitle = FindTitle();

    if (pTitle == nullptr)
    {
        return TitleMenuRootSequence::Result::NewGame; // nobody can choose, so the game begins
    }

    const TitleMenuRootSequence* const pMenu = pTitle->GetMenu();

    return pMenu != nullptr && pMenu->IsDone() ? std::optional(pMenu->GetResult()) : std::nullopt;
}

uint32_t GameMenus::GetTitleDifficulty(void) const
{
    TitleScreen* const pTitle = FindTitle();

    const TitleMenuRootSequence* const pMenu = pTitle != nullptr ? pTitle->GetMenu() : nullptr;
    const auto Difficulty = pMenu != nullptr ? pMenu->GetDifficulty() : TitleMenuRootSequence::Difficulty::Normal;

    return static_cast<uint32_t>(Difficulty);
}

void GameMenus::CloseTitle(void)
{
    UIManager::GetInstance().Close(Menu::Title);
}

bool GameMenus::IsTitleClosed(void) const
{
    return !UIManager::GetInstance().IsOpen(Menu::Title);
}

void GameMenus::OpenNameInput(void)
{
    UIManager::GetInstance().Open(Menu::NameInput);
}

bool GameMenus::IsNameInputDone(void) const
{
    return UIManager::GetInstance().IsDone(Menu::NameInput);
}

std::optional<std::string> GameMenus::GetName(void) const
{
    NameInputScreen* const pName = FindName();

    const NameInputRootSequence* const pSequence = pName != nullptr ? pName->GetSequence() : nullptr;

    if (pSequence == nullptr)
    {
        return GameProgress::GetInstance().GetData().m_PlayerName;
    }

    return !pSequence->IsCancelled() ? std::optional(pSequence->GetName()) : std::nullopt;
}

void GameMenus::CloseNameInput(void)
{
    UIManager::GetInstance().Close(Menu::NameInput);
}

bool GameMenus::IsNameInputClosed(void) const
{
    return !UIManager::GetInstance().IsOpen(Menu::NameInput);
}

/** @brief 0x1404C9550 (read). */
static void OpenQuickMenu(SystemShortScreen::Kind Kind)
{
    if (auto* const pQuick = FindScreen<SystemShortScreen>(Menu::Quick))
    {
        pQuick->SetKind(Kind);
    }

    UIManager::GetInstance().Open(Menu::Quick);
}

void GameMenus::UpdateLargeMap(const MenuInput& Input)
{
    UIManager& Menus = UIManager::GetInstance();

    if (Menus.IsOpen(Menu::LargeMap))
    {
        if (Menus.IsDone(Menu::LargeMap))
        {
            Menus.Close(Menu::LargeMap);
        }
    }
    else if (Input.IsMapPressed() && Menus.CanPlayerOpen())
    {
        Menus.Open(Menu::LargeMap);
    }
}

void GameMenus::OpenShop(const ShopRegister::Shop& Shop)
{
    if (ShopScreen* const pShop = FindScreen<ShopScreen>(Menu::Shop))
    {
        pShop->SetShop(Shop);
        UIManager::GetInstance().Open(Menu::Shop);
    }
}

bool GameMenus::IsShopOpen(void) const { return UIManager::GetInstance().IsOpen(Menu::Shop); }

void GameMenus::UpdateShop(void)
{
    UIManager& Menus = UIManager::GetInstance();

    if (Menus.IsOpen(Menu::Shop) && Menus.IsDone(Menu::Shop))
    {
        Menus.Close(Menu::Shop);
    }
}

bool GameMenus::IsPlayersMenuOpen(void) const
{
    const UIManager& Menus = UIManager::GetInstance();

    return Menus.IsOpen(Menu::Home) || Menus.IsOpen(Menu::Quick) || Menus.IsOpen(Menu::LargeMap) || Menus.IsOpen(Menu::Options) ||
           Menus.IsOpen(Menu::Shop) || Menus.IsOpen(Menu::Book);
}

void GameMenus::UpdateHome(const MenuInput& Input, bool IsWindowActive)
{
    m_bHasLostFocus = !IsWindowActive && (m_bHasLostFocus || m_bWasWindowActive);
    m_bWasWindowActive = IsWindowActive;

    UIManager& Menus = UIManager::GetInstance();
    auto* const pHome = FindScreen<SystemHomeScreen>(Menu::Home);

    if (pHome == nullptr)
    {
        return;
    }

    UpdateLoad();
    UpdateBook();

    if (Menus.IsOpen(Menu::Options))
    {
        UpdateOptions();
        return;
    }

    if (FindScreen<SystemShortScreen>(Menu::Quick) != nullptr && Menus.IsOpen(Menu::Quick))
    {
        if (Menus.IsDone(Menu::Quick))
        {
            Menus.Close(Menu::Quick);
            pHome->GoOn();
        }

        return;
    }

    if (!Menus.IsOpen(Menu::Home))
    {
        const bool IsAsked = Input.IsMenuPressed() || Input.IsKeyCancelPressed() || (m_bOpensWithoutFocus && m_bHasLostFocus &&
                                                                                        !SystemSettings::GetInstance().PlaysWithoutFocus());

        if (IsAsked && Menus.CanPlayerOpen())
        {
            Menus.Open(Menu::Home);
            m_bIsHomeAsked = true;
            m_bHasLostFocus = false;
        }

        return;
    }

    if (pHome->IsDone())
    {
        Menus.Close(Menu::Home);
    }

    if (!m_bIsHomeAsked || !(pHome->IsBehind() || pHome->IsDone()))
    {
        return;
    }

    m_bIsHomeAsked = false;

    if (const std::optional<HomeEntry> Choice = pHome->GetChoice())
    {
        capgras::Log("the player chooses number %d of the home menu", static_cast<int>(*Choice));

        switch (*Choice)
        {
        case HomeEntry::Book:
            Menus.Open(Menu::Book);
            break;

        case HomeEntry::Options:
            OpenOptions(true);
            break;

        case HomeEntry::Items:
        case HomeEntry::Weapons:
            OpenQuickMenu(*Choice == HomeEntry::Items ? SystemShortScreen::Kind::Items : SystemShortScreen::Kind::Weapons);
            break;

        default:
            capgras::NotBuilt(0x1404D76C0, "magic and orders in the home menu");
            break;
        }
    }
}

bool GameMenus::HidesGauges(void) const
{
    const WhiteBookScreen* const pBook = FindScreen<WhiteBookScreen>(Menu::Book);

    return pBook != nullptr && pBook->IsDown();
}

void GameMenus::UpdateBook(void)
{
    UIManager& Menus = UIManager::GetInstance();

    if (Menus.IsOpen(Menu::Book) && Menus.IsDone(Menu::Book))
    {
        Menus.Close(Menu::Book);
    }
}

void GameMenus::OpenDocument(int32_t Item)
{
    capgras::Log("the player reads the paper that is the thing %d", Item);
    capgras::NotBuilt(0x1404AB290, "letters and other papers");
}

void GameMenus::OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint)
{
    SaveMenuScreen* const pSaves = FindSaves();

    if (pSaves != nullptr)
    {
        pSaves->SetPurpose(Purpose, SavePoint);
    }

    UIManager::GetInstance().Open(Menu::Saveload);
}

bool GameMenus::IsSaveMenuDone(void) const
{
    return UIManager::GetInstance().IsDone(Menu::Saveload);
}

int32_t GameMenus::GetSaveSlot(void) const
{
    SaveMenuScreen* const pSaves = FindSaves();

    return pSaves != nullptr ? pSaves->GetSlot() : SaveloadMenuRootSequence::kNoSlot;
}

void GameMenus::CloseSaveMenu(void)
{
    UIManager::GetInstance().Close(Menu::Saveload);
}

bool GameMenus::IsSaveMenuClosed(void) const
{
    return !UIManager::GetInstance().IsOpen(Menu::Saveload);
}

void GameMenus::OpenOptions(bool IsFromHome)
{
    if (OptionScreen* const pOptions = FindScreen<OptionScreen>(Menu::Options))
    {
        pOptions->SetFromHome(IsFromHome);
    }

    UIManager::GetInstance().Open(Menu::Options);
}

bool GameMenus::IsOptionsDone(void) const
{
    return UIManager::GetInstance().IsDone(Menu::Options);
}

OptionMenuRootSequence::Result GameMenus::GetOptionsResult(void) const
{
    const OptionScreen* const pOptions = FindScreen<OptionScreen>(Menu::Options);

    return pOptions != nullptr ? pOptions->GetResult() : OptionMenuRootSequence::Result::None;
}

void GameMenus::CloseOptions(void)
{
    UIManager::GetInstance().Close(Menu::Options);
}

/**
 * @brief After the options the home is there again; else the parts of 0x140496820 (read) that leave the game.
 *
 * DELIBERATE DEVIATION: in retail the options stay open behind the menu of the save files and are there again when nothing is loaded, and
 * the picture fades before the map ends. Here the map goes on, and it ends at once.
 */
void GameMenus::UpdateOptions(void)
{
    using Result = OptionMenuRootSequence::Result;

    if (!IsOptionsDone())
    {
        return;
    }

    const Result Next = GetOptionsResult();
    auto* const pHome = FindScreen<SystemHomeScreen>(Menu::Home);
    CloseOptions();

    if (pHome != nullptr && Next == Result::None)
    {
        pHome->Return();
        m_bIsHomeAsked = true;
    }
    else if (pHome != nullptr)
    {
        pHome->GoOn();
    }

    switch (Next)
    {
    case Result::Load:
        CSaveDataMan::GetInstance().BeginLoad();
        m_bLoadsOverMap = true;
        break;
    case Result::Title:
        capgras::Log("the player leaves the game for the title");
        CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::Title);
        break;
    case Result::Quit:
        capgras::Log("the player leaves the game");
        CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::End);
        break;
    default:
        break;
    }
}

/** @brief A save file was chosen over a map: the game begins again with it, as after the title's menu. */
void GameMenus::UpdateLoad(void)
{
    if (!m_bLoadsOverMap || CSaveDataMan::GetInstance().IsBusy())
    {
        return;
    }

    m_bLoadsOverMap = false;

    if (CSaveDataMan::GetInstance().HasSucceeded())
    {
        CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::Game);
    }
}

void GameMenus::OpenGameOver(void)
{
    UIManager::GetInstance().Open(Menu::GameOver);
}

bool GameMenus::IsGameOverDone(void) const
{
    return UIManager::GetInstance().IsDone(Menu::GameOver);
}

GameOverRootSequence::Result GameMenus::GetGameOverResult(void) const
{
    const GameOverScreen* const pScreen = FindGameOver();

    return pScreen != nullptr ? pScreen->GetResult() : GameOverRootSequence::Result::Again;
}

void GameMenus::CloseGameOver(void)
{
    UIManager::GetInstance().Close(Menu::GameOver);
}
