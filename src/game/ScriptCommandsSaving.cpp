#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/CSaveDataMan.h"
#include "game/CScriptMan.h"
#include "game/FlagPoints.h"
#include "game/GameMenus.h"
#include "game/GameSaveDataManager.h"
#include "game/LoadingScreen.h"
#include "game/MapInfoWindow.h"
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

/**
 * @brief Writes the settings and what all save files share, without asking. 0x140709510 (read), with menu number 8:
 * SystemSaveloadMenuRootSequence, which has no picture of its own (0x1404BEB30, read). It says "saving" for a moment, and then what came of
 * it.
 */
static bool StartOptionSave(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1380;
    static constexpr int32_t kSaving = 1; // ours: the message, before the other one
    static constexpr int32_t kSavingText = 2179;
    static constexpr int32_t kSavedText = 2149;
    static constexpr int32_t kFailedText = 2182;
    static constexpr float kSavingSeconds = 0.75f;

    MapInfoWindow& Message = MapInfoWindow::GetInstance();

    switch (Call.m_State.m_Step)
    {
    case ScriptState::kStart:
        Message.Open(kSavingText);
        Call.m_Kept[0].Set(kSavingSeconds);
        Call.m_State.m_Step = kSaving;
        return true;

    case kSaving:
    {
        const float Rest = Call.m_Kept[0].GetFloat() - CScriptMan::GetInstance().GetDeltaSeconds();
        Call.m_Kept[0].Set(Rest);

        if (Rest > 0.0f)
        {
            return true;
        }

        const bool IsWritten = GameSaveDataManager::GetInstance().Write() == GameSaveDataManager::WriteResult::Written;
        capgras::Log(IsWritten ? "the settings are saved" : "the settings are not saved");
        Message.Close();
        Message.Open(IsWritten ? kSavedText : kFailedText);
        Call.m_State.m_Step = kEndAwaited;
        return true;
    }

    default:
        return Message.IsOpen();
    }
}

/** @brief Menus 4 and 17, one after the other. 0x140708ED0 (read). */
static bool StartLostWhiteBook(ScriptCall& Call)
{
    static constexpr int32_t kBookAwaited = 13290;
    static constexpr int32_t kFilesAwaited = 13312;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        UIManager::GetInstance().Open(UIManager::Menu::BookLost);
        Call.m_State.m_Step = kBookAwaited;
    }

    if (Call.m_State.m_Step == kBookAwaited)
    {
        if (UIManager::GetInstance().IsOpen(UIManager::Menu::BookLost))
        {
            return true;
        }

        UIManager::GetInstance().Open(UIManager::Menu::SaveLost);
        Call.m_State.m_Step = kFilesAwaited;
    }

    if (UIManager::GetInstance().IsOpen(UIManager::Menu::SaveLost))
    {
        return true;
    }

    TaskSound::GetInstance().PlaySe("se_core_sys_dend_fade");

    return false;
}

/** @brief Menu 5. 0x14070A7C0 (read). */
static bool StartResurrectWhiteBook(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 13477;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        UIManager::GetInstance().Open(UIManager::Menu::BookBack);
        Call.m_State.m_Step = kEndAwaited;
    }

    return UIManager::GetInstance().IsOpen(UIManager::Menu::BookBack);
}

/** @brief The save that gives up its place for ending D. 0x14070A850 (read). */
static bool StartSaveAfterD(ScriptCall&)
{
    capgras::NotBuilt(0x14070A850, "the save of ending D");

    return false;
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

/** @brief One of the endings, 0 to 5, has been seen. 0x1406F8600 with 0x1403B2E70 (read). */
static void SetEndingSeen(ScriptCall& Call)
{
    static constexpr int32_t kLast = 5;

    if (Call.GetInt(0) >= 0 && Call.GetInt(0) <= kLast)
    {
        ChangeSystemData().m_Endings |= 1u << Call.GetInt(0);

        CScriptMan::Settings New = CScriptMan::GetInstance().GetSettings();
        New.m_Endings = ChangeSystemData().m_Endings;
        CScriptMan::GetInstance().SetSettings(New);
    }
}

/** @brief 0x1406F3F30 and 0x1406F3F80 with 0x1403B3CF0 (read). */
template <uint8_t SystemSaveData::*Field>
static void SetAccomplished(ScriptCall& Call)
{
    ChangeSystemData().*Field = Call.GetInt(0) != 0 ? 1 : 0;
}

static constexpr ScriptCommand kSavingCommands[] = {
    { "_RequestSeriousDiaryLoading", &RequestSeriousDiary },
    { "_RequestDigitalizeLoading", &RequestDigitalLoading },
    { "_SetActiveWarpPoint", &SetActiveWarpPoint },
    { "_SetDisactiveWarpPoint", &SetInactiveWarpPoint },
    { "_SetActiveFlagPoint", &SetActiveFlagPoint },
    { "_SetAccessFlagPoint", &SetAccessFlagPoint },
    { "_StartWarpPointSelectWindow", &StartWarpPointSelectWindow },
    { "_SetClearScenario", &SetEndingSeen },
    { "_SetAccomplishedEndingD", &SetAccomplished<&SystemSaveData::m_HasAccomplishedD> },
    { "_SetAccomplishedEndingE", &SetAccomplished<&SystemSaveData::m_HasAccomplishedE> },
    { "_StartGameSave", &StartGameSave },
    { "_StartOptionSave", &StartOptionSave },
    { "_StartSaveDEnd", &StartSaveAfterD },
    { "_StartLostWhiteBook", &StartLostWhiteBook },
    { "_StartResurrectWhiteBook", &StartResurrectWhiteBook },
    { "_StartGameOver", &StartGameOver },
};

std::span<const ScriptCommand> GetSavingCommands(void) noexcept
{
    return kSavingCommands;
}
