#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/CSaveDataMan.h"
#include "game/FlagPoints.h"
#include "game/LoadingScreen.h"

/** @brief Commands about saving, the mail boxes and places of travelling where it is done, and what is seen while a map loads. */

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

/** @brief 0x14070B4D0 (read): a list of the places to which the player can travel. */
static bool StartWarpPointSelectWindow(ScriptCall&)
{
    capgras::NotBuilt(0x14070B4D0, "the list of the places to which the player can travel");

    return false;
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

/** @brief Writes the settings and what all save files share, without asking. 0x140709510 (read). */
static bool StartOptionSave(ScriptCall&)
{
    capgras::NotBuilt(0x140709510, "saving the settings without the save files");

    return false;
}

/** @brief The save that gives up its place for ending D. 0x14070A850 (read). */
static bool StartSaveAfterD(ScriptCall&)
{
    capgras::NotBuilt(0x14070A850, "the save of ending D");

    return false;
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

static constexpr ScriptCommand kSavingCommands[] = {
    { "_RequestSeriousDiaryLoading", &RequestSeriousDiary },
    { "_RequestDigitalizeLoading", &RequestDigitalLoading },
    { "_SetActiveWarpPoint", &SetActiveWarpPoint },
    { "_SetDisactiveWarpPoint", &SetInactiveWarpPoint },
    { "_SetActiveFlagPoint", &SetActiveFlagPoint },
    { "_SetAccessFlagPoint", &SetAccessFlagPoint },
    { "_StartWarpPointSelectWindow", &StartWarpPointSelectWindow },
    { "_StartGameSave", &StartGameSave },
    { "_StartOptionSave", &StartOptionSave },
    { "_StartSaveDEnd", &StartSaveAfterD },
};

std::span<const ScriptCommand> GetSavingCommands(void) noexcept
{
    return kSavingCommands;
}
