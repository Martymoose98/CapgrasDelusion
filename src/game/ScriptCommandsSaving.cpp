#include "game/ScriptCommands.h"

#include <algorithm>
#include <optional>
#include <string>

#include "capgras/Log.h"
#include "game/CSaveDataMan.h"
#include "game/CScriptMan.h"
#include "game/CTitleTask.h"
#include "game/FlagPoints.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/LoadingScreen.h"
#include "game/StaffRollScreen.h"
#include "game/SystemSettings.h"
#include "game/TaskSound.h"
#include "game/UIManager.h"

/**
 * @brief Commands about saving, the mail boxes and places of travelling where it is done, what is seen while a map loads, and what follows
 * when the player dies.
 */

/** @brief 0x1406F4D30 (read). In spite of its name the scripts also open the mail boxes with it. */
static void SetActiveWarpPoint(ScriptCall& Call)
{
    FlagPoints::GetInstance().SetActive(Call.GetInt(0), true);
}

/** @brief 0x1406F8AD0 (read). */
static void SetInactiveWarpPoint(ScriptCall& Call)
{
    FlagPoints::GetInstance().SetActive(Call.GetInt(0), false);
}

/** @brief 0x1406F4C70 (read); no script uses it. */
static void SetActiveFlagPoint(ScriptCall& Call)
{
    FlagPoints::GetInstance().SetActive(Call.GetInt(0), Call.GetInt(1) != 0);
}

/** @brief 0x1406F3EE0 (read): looks the point up and does nothing with it. */
static void SetAccessFlagPoint(ScriptCall&) {}

/** @brief 0x14070B4D0 (read): the places to which the player can travel from this one. A mail box would open the menu for saving. */
static bool StartWarpPointSelectWindow(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 14044;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        const FlagPoint* const pHere = FlagPoints::GetInstance().Find(Call.GetInt(0));
        Call.m_State.m_Step = kEndAwaited;

        if (pHere != nullptr && pHere->m_Kind == FlagPoint::kSavePoint)
        {
            CSaveDataMan::GetInstance().BeginSave(pHere->m_Number);
        }
        else
        {
            GameMenus::GetInstance().OpenTravel(Call.GetInt(0));
        }
    }

    return GameMenus::GetInstance().IsTravelOpen();
}

/** @brief The player may save now, as at a mail box: before a last fight, and at an end of the story. 0x140708340 (read). */
static bool StartGameSave(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1332;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        CSaveDataMan::GetInstance().BeginSave(Call.GetInt(0));
        Call.m_State.m_Step = kEndAwaited;
    }

    return CSaveDataMan::GetInstance().IsBusy();
}

/** @brief Waits until what is written is written, and the player has seen what came of it. */
static bool SaveSystem(ScriptCall& Call, int32_t EndAwaited)
{
    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        CSaveDataMan::GetInstance().BeginSaveSystem(true);
        Call.m_State.m_Step = EndAwaited;
    }

    return CSaveDataMan::GetInstance().IsBusy();
}

/** @brief Writes the settings and what all save files share, without asking. 0x140709510 (read). */
static bool StartOptionSave(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1380;

    return SaveSystem(Call, kEndAwaited);
}

/** @brief Menus 4 and 17, one after the other. 0x140708ED0 (read). */
static bool StartFadingOut(ScriptCall& Call)
{
    static constexpr int32_t kBookAwaited = 13290;
    static constexpr int32_t kFilesAwaited = 13312;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        UIManager::GetInstance().Open(UIManager::Menu::BookFadesOut);
        Call.m_State.m_Step = kBookAwaited;
    }

    if (Call.m_State.m_Step == kBookAwaited)
    {
        if (UIManager::GetInstance().IsOpen(UIManager::Menu::BookFadesOut))
        {
            return true;
        }

        UIManager::GetInstance().Open(UIManager::Menu::SavesFadeOut);
        Call.m_State.m_Step = kFilesAwaited;
    }

    if (UIManager::GetInstance().IsOpen(UIManager::Menu::SavesFadeOut))
    {
        return true;
    }

    TaskSound::GetInstance().PlaySe("se_core_sys_dend_fade");

    return false;
}

/** @brief Menu 5. 0x14070A7C0 (read). */
static bool StartFadingIn(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 13477;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        UIManager::GetInstance().Open(UIManager::Menu::BookFadesIn);
        Call.m_State.m_Step = kEndAwaited;
    }

    return UIManager::GetInstance().IsOpen(UIManager::Menu::BookFadesIn);
}


/**
 * @brief The menu after the player's death: the same map again, or the title. 0x140708120 (read). The script that calls it has gone back to
 * the last copy of the progress before, and never gets any further: its map goes. The steps are the lines of retail's source.
 */
static bool StartGameOver(ScriptCall& Call)
{
    static constexpr int32_t kChoiceAwaited = 1259;
    static constexpr int32_t kPauseEnds = 1261;
    static constexpr int32_t kMapEnds = 1269;
    static constexpr uint32_t kHeldBits = 0x5AF; // not the scripts, since this one waits here

    CScriptMan& Scripts = CScriptMan::GetInstance();
    GameMenus& Menus = GameMenus::GetInstance();

    switch (Call.m_State.m_Step)
    {
    case ScriptState::kStart:
        Scripts.SetPause(kHeldBits);
        Menus.OpenGameOver();
        Call.m_State.m_Step = kChoiceAwaited;
        break;

    case kChoiceAwaited:
        if (!Menus.IsGameOverDone())
        {
            break;
        }

        if (Menus.GetGameOverResult() == GameOverRootSequence::Result::Title)
        {
            capgras::Log("the player gives up: the title comes next");
            Scripts.SetNextPart(CScriptMan::NextPart::Title);
        }
        else
        {
            capgras::Log("the player tries again: the map begins anew");
            Scripts.RestartPhase(true);
        }

        Menus.CloseGameOver();
        Call.m_State.m_Step = kPauseEnds;
        break;

    case kPauseEnds:
        Scripts.SetPause(0);
        Call.m_State.m_Step = kMapEnds;
        break;

    default:
        break;
    }

    return true;
}

/** @brief 0x1406F1B40 (read). */
static void RequestSeriousDiary(ScriptCall&)
{
    LoadingScreen::GetInstance().RequestSeriousDiary();
}

/** @brief 0x1406F1B10 (read): the next map is loaded by a world that is made of numbers. */
static void RequestDigitalLoading(ScriptCall&)
{
    capgras::NotBuilt(0x1406F1B10, "the loading screen of the new ending");
}

/** @brief What all save files share. It is written with the next save. */
static SystemSaveData& ChangeSystemData(void)
{
    return GameSaveDataManager::GetInstance().ChangeSettings(static_cast<uint32_t>(CScriptMan::GetInstance().GetSettings().m_Language));
}

/** @brief The endings of the settings, and with them what the scripts ask for. 0x1403B2E70 and 0x1403B2E80 (read). */
static void ChangeEndings(uint32_t On, uint32_t Off)
{
    SystemSaveData& System = ChangeSystemData();
    System.m_Endings = (System.m_Endings | On) & ~Off;

    CScriptMan::Settings New = CScriptMan::GetInstance().GetSettings();
    New.m_Endings = System.m_Endings;
    CScriptMan::GetInstance().SetSettings(New);
}

/** @brief One of the endings, 0 to 5, has been seen. 0x1406F8600 with 0x1403B2E70 (read). */
static void SetEndingSeen(ScriptCall& Call)
{
    static constexpr int32_t kLast = 5;

    if (Call.GetInt(0) >= 0 && Call.GetInt(0) <= kLast)
    {
        ChangeEndings(1u << Call.GetInt(0), 0);
    }
}

/** @brief After the credits: GameSaveDataManager::CopyToSeventh. 0x140708070 (read). */
static bool StartGameClear(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1307;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        const auto Language = static_cast<uint32_t>(CScriptMan::GetInstance().GetSettings().m_Language);
        GameSaveDataManager::GetInstance().CopyToSeventh(GameProgress::GetInstance().GetData(), Language);
        ChangeEndings(kEndingD, 0);
        SystemSettings::GetInstance().ApplyDifficulty(ChangeSystemData());
    }

    return SaveSystem(Call, kEndAwaited);
}

/** @brief After other credits: the player saves, and the settings change. 0x14070A850 (read). */
static bool StartSaveAfterCredits(ScriptCall& Call)
{
    static constexpr int32_t kFileAwaited = 1402;
    static constexpr int32_t kEndAwaited = 1426;

    CSaveDataMan& Saves = CSaveDataMan::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Saves.BeginSaveAfterCredits();
        Call.m_State.m_Step = kFileAwaited;
    }

    if (Saves.IsBusy() || Call.m_State.m_Step == kEndAwaited)
    {
        return Saves.IsBusy();
    }

    GameSaveDataManager::GetInstance().KeepFirstThree(); // the copy comes before all changes

    SystemSaveData& System = ChangeSystemData();
    System.m_ForbiddenName[0] = '\0';
    System.m_HasClothes[Clothes_Kabuki] = 1;
    System.m_HasClothes[Clothes_Samurai] = 1;
    ChangeEndings(kEndingE, kEndingD);
    Saves.BeginSaveSystem(false);
    Call.m_State.m_Step = kEndAwaited;

    return Saves.IsBusy();
}

/** @brief 0x1406F3F30 and 0x1406F3F80 with 0x1403B3CF0 (read). */
template <uint8_t SystemSaveData::*Field>
static void SetAccomplished(ScriptCall& Call)
{
    ChangeSystemData().*Field = Call.GetInt(0) != 0 ? 1 : 0;
}

/** @brief A name is asked for; a flag says whether it is the player's. (the text of the question). 0x140708B70 (read). */
static bool StartJudgePlayerName(ScriptCall& Call)
{
    static constexpr int32_t kNameAwaited = 0x602;
    static constexpr int32_t kEndAwaited = 1; // ours: until the picture has gone
    static constexpr int32_t kIsRight = 0x5FB;

    GameMenus& Menus = GameMenus::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Menus.OpenNameInput(Call.GetInt(0));
        Call.m_State.m_Step = kNameAwaited;
    }

    if (Call.m_State.m_Step == kNameAwaited)
    {
        if (!Menus.IsNameInputDone())
        {
            return true;
        }

        const std::optional<std::string> Name = Menus.GetName();
        GameProgress& Progress = GameProgress::GetInstance();
        Progress.SetFlag(GameProgress::Set::Game, kIsRight, Name && *Name == Progress.GetData().m_PlayerName);
        Menus.CloseNameInput();
        Call.m_State.m_Step = kEndAwaited;
    }

    return !Menus.IsNameInputClosed();
}

/**
 * @brief The credits: (how long they take, which ending). 0x14070AA80 (read). Before those of ending E comes the title, when the music of
 * the other game is chosen.
 */
static bool StartStaffRoll(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 0x6CC;
    static constexpr int32_t kGone = 0x6D2;

    UIManager& Menus = UIManager::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        const auto Which = static_cast<StaffRoll::List>(
            std::clamp(Call.GetInt(1), static_cast<int32_t>(StaffRoll::List::EndingA), static_cast<int32_t>(StaffRoll::List::EndingE)));

        if (auto* const pCredits = dynamic_cast<StaffRollScreen*>(Menus.GetScreen(UIManager::Menu::Credits)))
        {
            const bool ShowsTitle = Which == StaffRoll::List::EndingE && ChangeSystemData().m_HasTitleMusic != 0;
            pCredits->SetOrder({ .m_List = Which, .m_Seconds = Call.GetFloat(0), .m_bShowsTitle = ShowsTitle });
        }

        Menus.Open(UIManager::Menu::Credits);
        Call.m_State.m_Step = kEndAwaited;

        return true;
    }

    if (Call.m_State.m_Step == kEndAwaited)
    {
        if (Menus.IsDone(UIManager::Menu::Credits))
        {
            Menus.Close(UIManager::Menu::Credits);
            Call.m_State.m_Step = kGone;
        }

        return true;
    }

    return Menus.IsOpen(UIManager::Menu::Credits);
}

/**
 * @brief Whether one of them wears something else than usual: 1 to 4 for the two of the player, Kaine and Emil, 0 for any of them.
 * 0x1406ECD50 with 0x1403B0B30 (read).
 */
static void HasOtherClothes(ScriptCall& Call)
{
    const SystemSaveData& System = ChangeSystemData();
    const uint32_t All[] = { System.m_Clothes[0], System.m_Clothes[1], System.m_Clothes[2], System.m_EmilsClothes };
    const int32_t Who = Call.GetInt(0);
    const auto IsOther = [](uint32_t Worn) { return Worn != Clothes_Usual; };

    if (Who == 0)
    {
        Call.Answer(std::ranges::any_of(All, IsOther) ? 1 : 0);
    }
    else if (Who > 0 && Who <= static_cast<int32_t>(std::size(All)))
    {
        Call.Answer(IsOther(All[Who - 1]) ? 1 : 0);
    }
}

/** @brief The next loading screen begins with nothing but its colour. 0x1406FE980 (read). */
static void SetLoadingBlank(ScriptCall&)
{
    static constexpr float kSeconds = 5.0f; // 0x140AC24D0

    LoadingScreen::GetInstance().SetFirstBlank(kSeconds);
}

/**
 * @brief 0x14070BCE0 and 0x1406F3FD0 (read).
 *
 * DELIBERATE DEVIATION: achievements belong to the shop where the game was bought, and this program does not talk to it.
 */
static void IgnoreAchievement(ScriptCall&) {}

static constexpr ScriptCommand kSavingCommands[] = {
    { "_RequestSeriousDiaryLoading", &RequestSeriousDiary },
    { "_RequestDigitalizeLoading", &RequestDigitalLoading },
    { "_SetActiveWarpPoint", &SetActiveWarpPoint },
    { "_SetDisactiveWarpPoint", &SetInactiveWarpPoint },
    { "_SetActiveFlagPoint", &SetActiveFlagPoint },
    { "_SetAccessFlagPoint", &SetAccessFlagPoint },
    { "_StartWarpPointSelectWindow", &StartWarpPointSelectWindow },
    { "_SetClearScenario", &SetEndingSeen },
    { "_SetReadLastSoundNovelFlag", &SetAccomplished<&SystemSaveData::m_HasReadLastPages> },
    { "_IsChangingCostume", &HasOtherClothes },
    { "_SetNowLoadingInitialBlank", &SetLoadingBlank },
    { "_UnlockAchievement", &IgnoreAchievement },
    { "_SetAchievementProgressParam", &IgnoreAchievement },
    { "_SetAccomplishedEndingD", &SetAccomplished<&SystemSaveData::m_HasAccomplishedD> },
    { "_SetAccomplishedEndingE", &SetAccomplished<&SystemSaveData::m_HasAccomplishedE> },
    { "_StartGameSave", &StartGameSave },
    { "_StartOptionSave", &StartOptionSave },
    { "_StartSaveDEnd", &StartSaveAfterCredits },
    { "_StartGameClear", &StartGameClear },
    { "_StartJudgePlayerName", &StartJudgePlayerName },
    { "_StartStaffRoll", &StartStaffRoll },
    { "_StartLostWhiteBook", &StartFadingOut },
    { "_StartResurrectWhiteBook", &StartFadingIn },
    { "_StartGameOver", &StartGameOver },
};

std::span<const ScriptCommand> GetSavingCommands(void) noexcept
{
    return kSavingCommands;
}
