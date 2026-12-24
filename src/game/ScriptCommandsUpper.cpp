#include "game/ScriptCommands.h"

#include <cstring>
#include <optional>
#include <string>

#include "capgras/Log.h"
#include "game/CGameTask.h"
#include "game/CSaveDataMan.h"
#include "game/CScriptMan.h"
#include "game/GameDifficult.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/LoadingScreen.h"
#include "game/ScreenFade.h"

/**
 * @brief Commands of the two scripts above a map: the way between the title, the menus and the game, and from map to map. Retail's tables
 * are at 0x141306570 and 0x141306710; what they have in common with the maps' is in the other files.
 */

using NextPart = CScriptMan::NextPart;
using StartMode = TitleMenuRootSequence::StartMode;
using TitleResult = TitleMenuRootSequence::Result;

// ---- what the parts tell each other -------------------------------------------------------------------------------------

/** @brief 0: which part of the game comes next. 1: why the last map has ended. 0x1406EC9D0 (read). */
static void GetValue(ScriptCall& Call)
{
    static constexpr int32_t kNextPart = 0;
    static constexpr int32_t kMapEnd = 1;

    switch (Call.GetInt(0))
    {
    case kNextPart:
        Call.Answer(static_cast<int32_t>(CScriptMan::GetInstance().GetNextPart()));
        break;
    case kMapEnd:
        Call.Answer(static_cast<int32_t>(CGameTask::GetInstance().GetMapEnd()));
        break;
    default:
        Call.Answer(0);
        break;
    }
}

/** @brief Only the first of the two can be set. 0x140706510 (read). */
static void SetValue(ScriptCall& Call)
{
    if (Call.GetInt(0) == 0)
    {
        CScriptMan::GetInstance().SetNextPart(static_cast<NextPart>(Call.GetInt(1)));
    }
}

/** @brief 0x1406ECC80 (read). */
static void InitSaveData(ScriptCall&)
{
    GameProgress::GetInstance().StartNewGame();
}

// ---- the title and the menus --------------------------------------------------------------------------------------------

/** @brief Which part comes after the title. In 0x14070AE10 (read). */
static NextPart GetPartAfterTitle(TitleResult Choice) noexcept
{
    switch (Choice)
    {
    case TitleResult::NewGame:
        return NextPart::NewGame;
    case TitleResult::LoadGame:
        return NextPart::LoadGame;
    case TitleResult::Settings:
        return NextPart::Options;
    case TitleResult::Chapter:
        return NextPart::Game;
    default:
        return NextPart::Title;
    }
}

/**
 * @brief Shows the title until the player has chosen. 0x14070AE10 (read).
 *
 * The argument says where it begins: 1 at "press any button", 2 in the menu, else with the logos. Retail also brings and frees the 3D scene
 * behind it here (snow::TitleBG); ours belongs to the TitleScreen. The steps' numbers are the lines of retail's source.
 */
static bool StartTitle(ScriptCall& Call)
{
    static constexpr int32_t kTitleAwaited = 235;
    static constexpr int32_t kLoadingScreenAwaited = 265;
    static constexpr int32_t kChoiceAwaited = 313;
    static constexpr int32_t kEndAwaited = 325;

    GameMenus& Menus = GameMenus::GetInstance();
    CScriptMan& Scripts = CScriptMan::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        const int32_t Mode = Call.GetInt(0);
        Menus.OpenTitle(Mode == 1 ? StartMode::PressAnyButton : Mode == 2 ? StartMode::MainMenu : StartMode::Logos);
        LoadingScreen::GetInstance().ShowForTitle();
        Call.m_State.m_Step = kTitleAwaited;
    }

    if (Call.m_State.m_Step == kTitleAwaited)
    {
        if (!Menus.IsTitleReady())
        {
            return true;
        }

        LoadingScreen::GetInstance().Hide();
        Call.m_State.m_Step = kLoadingScreenAwaited;
    }

    if (Call.m_State.m_Step == kLoadingScreenAwaited)
    {
        if (LoadingScreen::GetInstance().IsVisible())
        {
            return true;
        }

        ScreenFade::GetInstance().ShowPicture(ScreenFade::Colour::Black, 0.0f);
        Call.m_State.m_Step = kChoiceAwaited;
    }

    if (Call.m_State.m_Step == kChoiceAwaited)
    {
        const std::optional<TitleResult> Choice = Menus.GetTitleChoice();

        if (!Choice)
        {
            return true;
        }

        // Whatever the choice was, nothing is left of the game before: 0x1404F0EA4 and 0x1404EF427 (read), both in the title's menu.
        GameProgress::GetInstance().StartNewGame();
        Scripts.SetNextPart(GetPartAfterTitle(*Choice));

        if (*Choice == TitleResult::NewGame)
        {
            // 0x1404F0DE0: the difficulty belongs to the settings, not to the save file.
            const auto Language = static_cast<uint32_t>(Scripts.GetSettings().m_Language);
            GameSaveDataManager::GetInstance().ChangeSettings(Language).m_Difficulty = Menus.GetTitleDifficulty();
            snow::GameDifficult::GetInstance().SetLevel(static_cast<snow::GameDifficult::Level>(Menus.GetTitleDifficulty()));
        }

        if (const ChapterMenu* const pChapters = Menus.GetTitleChapter(); *Choice == TitleResult::Chapter && pChapters != nullptr)
        {
            if (const std::string Name = GameSaveDataManager::GetInstance().FindNewestName(); !Name.empty())
            {
                strncpy_s(GameProgress::GetInstance().GetData().m_PlayerName, Name.c_str(), _TRUNCATE);
            }

            Chapters::Begin(pChapters->GetChapter(), pChapters->GetDone(), GameProgress::GetInstance());
        }

        capgras::Log("the title is over; part %d of the game comes next", static_cast<int32_t>(Scripts.GetNextPart()));
        Menus.CloseTitle();
        Call.m_State.m_Step = kEndAwaited;
    }

    return !Menus.IsTitleClosed();
}

/**
 * @brief 0x140709150 (read): the options' menu, and then the title again. Not built: when the language of the texts is another than that of
 * the save files after an ending, retail has the title tell the player so and opens the options once more.
 */
static bool StartOption(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 410;

    GameMenus& Menus = GameMenus::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Menus.OpenOptions(false);
        Call.m_State.m_Step = kEndAwaited;
    }

    if (!Menus.IsOptionsDone())
    {
        return true;
    }

    const bool IsQuit = Menus.GetOptionsResult() == OptionMenuRootSequence::Result::Quit;
    Menus.CloseOptions();
    CScriptMan::GetInstance().SetNextPart(IsQuit ? NextPart::End : NextPart::Title);

    return false;
}

/** @brief "Continue": the menu with the save files, and then the game or the title again. 0x140708DC0 (read). */
static bool StartLoad(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1; // ours; retail's was not noted

    CSaveDataMan& Saving = CSaveDataMan::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Saving.BeginLoad();
        Call.m_State.m_Step = kEndAwaited;
    }

    if (Saving.IsBusy())
    {
        return true;
    }

    CScriptMan::GetInstance().SetNextPart(Saving.HasSucceeded() ? NextPart::Game : NextPart::Title);

    return false;
}

/** @brief Asks for the player's name, which goes into the save's block. 0x1407086E0 (read). */
static bool StartInputPlayerName(ScriptCall& Call)
{
    static constexpr int32_t kNameAwaited = 653;
    static constexpr int32_t kEndAwaited = 654; // ours: retail's picture goes on by itself

    GameMenus& Menus = GameMenus::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Menus.OpenNameInput();
        Call.m_State.m_Step = kNameAwaited;
    }

    if (Call.m_State.m_Step == kNameAwaited)
    {
        if (!Menus.IsNameInputDone())
        {
            return true;
        }

        const std::optional<std::string> Name = Menus.GetName();

        if (Name)
        {
            strncpy_s(GameProgress::GetInstance().GetData().m_PlayerName, Name->c_str(), _TRUNCATE);
        }

        CScriptMan::GetInstance().SetNextPart(Name ? NextPart::Game : NextPart::Title);
        Menus.CloseNameInput();
        Call.m_State.m_Step = kEndAwaited;
    }

    return !Menus.IsNameInputClosed();
}

/** @brief 0x14003EA60 (read), which does nothing in this version: a lesson and a farewell of the trial versions of 2010. */
static bool DoNotWait(ScriptCall&)
{
    return false;
}

// ---- the game -----------------------------------------------------------------------------------------------------------

/**
 * @brief Runs the script of the game until it ends, or until another part is asked for. 0x140707EF0 (read). Retail then ends the task of
 * the game, and with it the map; ours lets the map go and waits until it is gone.
 */
static bool StartGame(ScriptCall& Call)
{
    static constexpr int32_t kGameRuns = 555;
    static constexpr int32_t kEndAwaited = 566;

    CScriptMan& Scripts = CScriptMan::GetInstance();
    CGameTask& Game = CGameTask::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Scripts.GetGame().SetCall(Call.GetText(0), Call.GetText(1));
        Call.m_State.m_Step = kGameRuns;
    }

    if (Call.m_State.m_Step == kGameRuns)
    {
        const bool IsThere = Scripts.GetGame().IsWanted() || Scripts.GetGame().IsRunning();

        if (Scripts.GetNextPart() == NextPart::None && IsThere)
        {
            return true;
        }

        Scripts.EndPhase(CGameTask::MapEnd::NextMap);
        Scripts.GetGame().Close();
        Call.m_State.m_Step = kEndAwaited;
    }

    if (!Game.IsWithoutMap())
    {
        return true;
    }

    if (Scripts.GetNextPart() == NextPart::None)
    {
        Scripts.SetNextPart(NextPart::Title);
    }

    return false;
}

/** @brief Runs the script of a map until the map is gone. 0x140709BE0 (read). */
static bool StartPhase(ScriptCall& Call)
{
    static constexpr int32_t kGameAwaited = 960;
    static constexpr int32_t kStartAwaited = 987;
    static constexpr int32_t kEndAwaited = 1002;

    CGameTask& Game = CGameTask::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart || Call.m_State.m_Step == kGameAwaited)
    {
        Call.m_State.m_Step = kGameAwaited;

        if (!Game.IsWithoutMap())
        {
            return true;
        }

        CScriptMan::GetInstance().SetPhase(Call.GetText(0));
        Call.m_State.m_Step = kStartAwaited;
    }

    if (Call.m_State.m_Step == kStartAwaited)
    {
        if (!Game.IsMapRunning())
        {
            return true;
        }

        Call.m_State.m_Step = kEndAwaited;
    }

    return !Game.IsWithoutMap();
}

/** @brief The first letter of a script's name says to which part of the story it belongs. 0x1406ED650, 0x1406ED6B0, 0x1406ED710 (read). */
template <char First, char Second>
static void IsNextOfPart(ScriptCall& Call)
{
    const char Letter = Call.GetText(0)[0];
    Call.Answer(Letter == First || Letter == Second ? 1 : 0);
}

/** @brief Where the story goes on when a part of the game that is still being installed is over. 0x1406EBF20 and 0x1407010E0 (read). */
static void GetRealNextPhase(ScriptCall& Call)
{
    Call.Answer(CScriptMan::GetInstance().GetRealNextPhase());
}

static void SetRealNextPhase(ScriptCall& Call)
{
    CScriptMan::GetInstance().SetRealNextPhase(Call.GetText(0));
}

static constexpr ScriptCommand kUpperCommands[] = {
    { "_GetValue", &GetValue },
    { "_SetValue", &SetValue },
    { "_InitSaveData", &InitSaveData },
    { "_StartTitle", &StartTitle },
    { "_StartOption", &StartOption },
    { "_StartLoad", &StartLoad },
    { "_StartInputPlayerName", &StartInputPlayerName },
    { "_StartOperation", &DoNotWait },
    { "_StartToBeContinue", &DoNotWait },
    { "_StartGame", &StartGame },
    { "_StartPhase", &StartPhase },
    { "_IsNextAPart", &IsNextOfPart<'A', 'C'> },
    { "_IsNextBPart", &IsNextOfPart<'B', 'D'> },
    { "_IsNextEPart", &IsNextOfPart<'E', 'E'> },
    { "_GetRealNextPhase", &GetRealNextPhase },
    { "_SetRealNextPhase", &SetRealNextPhase },
};

std::span<const ScriptCommand> GetUpperCommands(void) noexcept
{
    return kUpperCommands;
}
