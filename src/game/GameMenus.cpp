#include "game/GameMenus.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/CSaveDataMan.h"
#include "game/CScriptMan.h"
#include "game/CTalkWindow.h"
#include "game/FlagPoints.h"
#include "game/GameProgress.h"
#include "game/GameOverScreen.h"
#include "game/GameSaveDataManager.h"
#include "game/NameInputScreen.h"
#include "game/OptionScreen.h"
#include "game/QuestMapScreen.h"
#include "game/QuestTable.h"
#include "game/SaveMenuScreen.h"
#include "game/ScriptCallbacks.h"
#include "game/ShopScreen.h"
#include "game/SystemHomeScreen.h"
#include "game/SystemSettings.h"
#include "game/SystemShortScreen.h"
#include "game/TitleScreen.h"
#include "game/TravelScreen.h"
#include "game/UIManager.h"
#include "game/WeaponMan.h"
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

const ChapterMenu* GameMenus::GetTitleChapter(void) const
{
    TitleScreen* const pTitle = FindTitle();
    const TitleMenuRootSequence* const pMenu = pTitle != nullptr ? pTitle->GetMenu() : nullptr;

    return pMenu != nullptr ? &pMenu->GetChapters() : nullptr;
}

void GameMenus::CloseTitle(void)
{
    UIManager::GetInstance().Close(Menu::Title);
}

bool GameMenus::IsTitleClosed(void) const
{
    return !UIManager::GetInstance().IsOpen(Menu::Title);
}

void GameMenus::OpenNameInput(int32_t QuestionText)
{
    if (NameInputScreen* const pName = FindName())
    {
        pName->SetQuestion(QuestionText, QuestionText != 0);
    }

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
           Menus.IsOpen(Menu::Shop) || Menus.IsOpen(Menu::Book) || Menus.IsOpen(Menu::QuickMagic) ||
           Menus.IsOpen(Menu::Tutorials) || Menus.IsOpen(Menu::Travel) || Menus.IsOpen(Menu::DebolMap) ||
           (Menus.IsOpen(Menu::Records) && FindScreen<RecordScreen>(Menu::Records)->IsForPlayer());
}

GameMenus::HomeWish GameMenus::FindHomeWish(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr float kHeldLong = 1.0f;

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const uint8_t Bits = Input.m_bIsActive ? static_cast<uint8_t>(Input.m_Menu | Input.m_KeyCancel) : uint8_t(0); // Escape is ours

    if (!UIManager::GetInstance().CanPlayerOpen())
    {
        m_bIsHomeHeld = false;
        return HomeWish::None;
    }

    if ((Bits & BUTTON_PRESSED) != 0)
    {
        m_bIsHomeHeld = true;
        m_HomeHeldSeconds = 0.0f;
    }

    if (!m_bIsHomeHeld)
    {
        return HomeWish::None;
    }

    m_HomeHeldSeconds += DeltaSeconds;
    const bool IsLong = m_HomeHeldSeconds >= kHeldLong;

    if (IsLong && (Data.m_bHasWhiteBook != 0 || Data.m_bIsKaineStory == 1) && UIManager::GetInstance().IsAllowed(UIManager::Switch::Magic))
    {
        m_bIsHomeHeld = false;
        return HomeWish::Magic;
    }

    if ((Bits & BUTTON_HELD) != 0)
    {
        return HomeWish::None;
    }

    m_bIsHomeHeld = false;

    return IsLong ? HomeWish::None : HomeWish::Home;
}

/** @brief The last weapon of a kind, or the first there is. 0x1404C9630 (read). @param Kind as in the save: 0 to 2 */
static void TakeWeaponOfKind(size_t Kind)
{
    static constexpr int32_t kFirstWeapons[] = { 0, 20, 40 };

    const int32_t Last = GameProgress::GetInstance().GetData().m_WeaponsOfKinds[Kind];
    WeaponMan::GetInstance().Choose(Last >= 0 ? Last : kFirstWeapons[Kind]);
}

void GameMenus::UpdateQuickLists(const MenuInput& Input, float DeltaSeconds)
{
    using Kind = SystemShortScreen::Kind;
    using Switch = UIManager::Switch;

    static constexpr float kHeldLong = 1.0f; // as for the home menu

    UIManager& Menus = UIManager::GetInstance();

    if (!Menus.CanPlayerOpen() || !Input.m_bIsActive || FindScreen<SystemShortScreen>(Menu::Quick) == nullptr)
    {
        m_QuickHeld.reset();
        return;
    }

    if ((Input.m_QuickLists.front() & BUTTON_PRESSED) != 0 && Menus.IsAllowed(Switch::Items))
    {
        OpenQuickMenu(Kind::QuickItems);
        return;
    }

    for (size_t Button = 1; Button < Input.m_QuickLists.size(); ++Button)
    {
        if ((Input.m_QuickLists[Button] & BUTTON_PRESSED) != 0)
        {
            m_QuickHeld = Button;
            m_QuickHeldSeconds = 0.0f;
        }
    }

    if (!m_QuickHeld)
    {
        return;
    }

    m_QuickHeldSeconds += DeltaSeconds;
    const bool IsLong = m_QuickHeldSeconds >= kHeldLong;

    if (!IsLong && (Input.m_QuickLists[*m_QuickHeld] & BUTTON_HELD) != 0)
    {
        return;
    }

    const SystemSaveData* const pSystem = GameSaveDataManager::GetInstance().GetSystemData();
    const bool HasKinds = GameProgress::GetInstance().IsSecondHalf();
    const bool SwitchesByShort = HasKinds && pSystem != nullptr && pSystem->m_SwitchesWeaponsQuickly != 0;
    const size_t Which = *std::exchange(m_QuickHeld, std::nullopt);

    if (!Menus.IsAllowed(Switch::Weapons))
    {
        return;
    }

    if (IsLong != SwitchesByShort)
    {
        if (HasKinds)
        {
            TakeWeaponOfKind(Which - 1);
        }
    }
    else if (SystemShortScreen::CanOpen(static_cast<Kind>(Which)))
    {
        OpenQuickMenu(static_cast<Kind>(Which));
    }
}

void GameMenus::UpdateHome(const MenuInput& Input, bool IsWindowActive, float DeltaSeconds)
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
    UpdateTravel();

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

    UpdateQuickLists(Input, DeltaSeconds);

    if (!Menus.IsOpen(Menu::Home))
    {
        const HomeWish Wish = FindHomeWish(Input, DeltaSeconds);
        const bool IsAsked =
            Wish == HomeWish::Home || (m_bOpensWithoutFocus && m_bHasLostFocus && !SystemSettings::GetInstance().PlaysWithoutFocus());

        if (Wish == HomeWish::Magic)
        {
            Menus.Open(Menu::QuickMagic);
        }
        else if (IsAsked && Menus.CanPlayerOpen())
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
        {
            using Kind = SystemShortScreen::Kind;

            const Kind Items = GameProgress::GetInstance().GetData().m_bIsKaineStory == 1 ? Kind::KaineItems : Kind::Items;
            OpenQuickMenu(*Choice == HomeEntry::Items ? Items : Kind::Weapons);
            break;
        }

        case HomeEntry::Tutorials:
            Menus.Open(Menu::Tutorials);
            break;

        case HomeEntry::Magic: // pages of the home menu itself
        case HomeEntry::Orders:
            break;
        }
    }
}

bool GameMenus::HidesGauges(void) const
{
    const WhiteBookScreen* const pBook = FindScreen<WhiteBookScreen>(Menu::Book);

    return (pBook != nullptr && pBook->IsDown()) || IsRecordOpen() || IsShopOpen();
}

void GameMenus::UpdateBook(void)
{
    UIManager& Menus = UIManager::GetInstance();

    // The last three hold the game, and with it the script that waits for them, so it cannot close them itself.
    for (const Menu Number : { Menu::Book, Menu::QuickMagic, Menu::Tutorials, Menu::BookFadesOut, Menu::BookFadesIn, Menu::SavesFadeOut })
    {
        if (Menus.IsOpen(Number) && Menus.IsDone(Number))
        {
            Menus.Close(Number);
        }
    }
}

/** @brief The script of the map does the rest: it lets the player go there, or lets them go. */
static void AnswerTravel(int32_t Wanted, int32_t Here)
{
    ScriptValues Arguments;
    Arguments.Add(Wanted);
    Arguments.Add(Here);
    capgras::Log("the player is at place %d and wants to go to %d", Here, Wanted);
    ScriptCallbacks::GetInstance().Request("SelectWarpPoint", &Arguments);
}

bool GameMenus::OpenTravel(int32_t Here)
{
    static constexpr int32_t kNowhere = -1;
    static constexpr int32_t kWhereTo = 1400100;
    static constexpr int32_t kStay = 1400000;

    const FlagPoint* const pHere = FlagPoints::GetInstance().Find(Here);
    const std::vector<const FlagPoint*> Others = FlagPoints::GetInstance().FindOthers(Here);

    if (pHere == nullptr || Others.empty() || IsTravelOpen())
    {
        return false;
    }

    m_TravelsFrom = Here;

    if (TravelScreen* const pTravel = pHere->m_Kind <= TravelScreen::kWells ? FindScreen<TravelScreen>(Menu::Travel) : nullptr)
    {
        std::vector<TravelScreen::Place> Places;
        std::ranges::transform(Others, std::back_inserter(Places),
                               [](const FlagPoint* pOther) { return TravelScreen::Place{ pOther->m_Number, pOther->m_NameText }; });
        pTravel->SetPlaces(pHere->m_Kind, { pHere->m_Number, pHere->m_NameText }, std::move(Places));
        UIManager::GetInstance().Open(Menu::Travel);

        return true;
    }

    CTalkWindow& Window = CTalkWindow::GetInstance();
    Window.SetChoiceTitle(kWhereTo);

    for (const FlagPoint* const pOther : Others)
    {
        Window.AddChoice(pOther->m_NameText, pOther->m_Number);
    }

    Window.AddChoice(kStay, kNowhere);

    return Window.StartChoices([Here](int32_t Wanted) { AnswerTravel(Wanted, Here); });
}

bool GameMenus::IsTravelOpen(void) const { return UIManager::GetInstance().IsOpen(Menu::Travel); }

void GameMenus::OpenQuestMap(void)
{
    const QuestRecord* const pQuest = QuestTable::GetInstance().Find(GameProgress::GetInstance().GetData().m_MediatedQuest);
    QuestMapScreen* const pMap = FindScreen<QuestMapScreen>(Menu::DebolMap);

    if (pQuest == nullptr || pMap == nullptr || AreaMap::GetInBook(pQuest->m_ClientMap) == nullptr)
    {
        return;
    }

    QuestMapScreen::Client Client;
    Client.m_Map = pQuest->m_ClientMap;
    std::ranges::copy(pQuest->m_ClientOnMap, std::begin(Client.m_OnMap));
    std::ranges::copy(pQuest->m_ClientInWorld, std::begin(Client.m_InWorld));
    pMap->SetClient(Client);
    UIManager::GetInstance().Open(Menu::DebolMap);
}

bool GameMenus::IsQuestMapOpen(void) const { return UIManager::GetInstance().IsOpen(Menu::DebolMap); }

void GameMenus::UpdateTravel(void)
{
    static constexpr int32_t kNowhere = -1;

    UIManager& Menus = UIManager::GetInstance();

    if (Menus.IsOpen(Menu::DebolMap) && Menus.IsDone(Menu::DebolMap))
    {
        Menus.Close(Menu::DebolMap);
    }

    if (Menus.IsOpen(Menu::Travel) && Menus.IsDone(Menu::Travel))
    {
        const TravelScreen* const pTravel = FindScreen<TravelScreen>(Menu::Travel);
        Menus.Close(Menu::Travel);
        AnswerTravel(pTravel != nullptr ? pTravel->GetChosen().value_or(kNowhere) : kNowhere, m_TravelsFrom);
    }
}

void GameMenus::OpenRecord(const RecordScreen::Request& What)
{
    if (RecordScreen* const pRecord = FindScreen<RecordScreen>(Menu::Records); pRecord != nullptr && !IsRecordOpen())
    {
        capgras::Log("a paper opens: the thing %d, the picture \"%s\"", What.m_Item, What.m_Picture.c_str());
        pRecord->SetRequest(What);
        UIManager::GetInstance().Open(Menu::Records);
    }
}

void GameMenus::OpenDocument(int32_t Item)
{
    OpenRecord({ .m_Item = Item,
                 .m_bHasBackground = false,
                 .m_bIsFromBook = true,
                 .m_OpenSound = static_cast<int32_t>(BookSound::TurnPage),
                 .m_CloseSound = static_cast<int32_t>(BookSound::PageDown) });
}

bool GameMenus::IsRecordOpen(void) const { return UIManager::GetInstance().IsOpen(Menu::Records); }

bool GameMenus::IsRecordMoving(void) const
{
    const RecordScreen* const pRecord = FindScreen<RecordScreen>(Menu::Records);

    return pRecord != nullptr && IsRecordOpen() && pRecord->IsMoving();
}

void GameMenus::UpdateRecord(void)
{
    UIManager& Menus = UIManager::GetInstance();

    if (IsRecordOpen() && Menus.IsDone(Menu::Records))
    {
        Menus.Close(Menu::Records);
    }
}

void GameMenus::CloseRecord(bool AtOnce)
{
    if (!IsRecordOpen())
    {
        return;
    }

    FindScreen<RecordScreen>(Menu::Records)->End();

    if (AtOnce)
    {
        UIManager::GetInstance().Close(Menu::Records);
    }
}

void GameMenus::OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint, bool IsAfterCredits)
{
    SaveMenuScreen* const pSaves = FindSaves();

    if (pSaves != nullptr)
    {
        pSaves->SetPurpose(Purpose, SavePoint, IsAfterCredits);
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
