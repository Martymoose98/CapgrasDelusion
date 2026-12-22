#include "game/ScriptCommands.h"

#include <array>

#include "capgras/Log.h"
#include "game/RadioWindow.h"

/** @brief What retail's command does too: nothing at all (0x1406E5E80 and 0x14003CC50, read). */
static void DoNothing(ScriptCall&) {}

// ---- radio ------------------------------------------------------------------------------------------------------------------------------

/** @brief 0x140700F00 (read). */
static void SetRadio(ScriptCall& Call)
{
    RadioWindow::GetInstance().Set(Call.GetInt(0));
}

/** @brief 0x140700F60 (read): the voice comes from an actor. */
static void SetRadioWithActor(ScriptCall& Call)
{
    capgras::NotBuilt(0x1400C9E90, "a voice of the radio that comes from where its speaker stands");
    RadioWindow::GetInstance().Set(Call.GetInt(0));
}

/** @brief Goes on when nothing is said any more. 0x14070A6B0 (read). */
static bool StartRadio(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x320B;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        RadioWindow::GetInstance().Set(Call.GetInt(0));
        Call.m_State.m_Step = kStep;
    }

    return RadioWindow::GetInstance().IsOpen();
}

/** @brief 0x1406E5DF0 (read). */
static void CloseRadioWindow(ScriptCall& Call)
{
    RadioWindow::GetInstance().Close(Call.GetInt(0) != 0);
}

/** @brief 0x1406E9430 (read). */
static void ForceCloseRadioWindow(ScriptCall&)
{
    RadioWindow::GetInstance().CloseAll();
}

/** @brief 0x1406E5E20 (read). */
static void CloseRadioWindowAfterNowSentence(ScriptCall& Call)
{
    RadioWindow::GetInstance().CloseAfterSentence(Call.GetInt(0) != 0);
}

/** @brief 0x1406E5E50 (read): nothing more is said, and what is said now is only heard. */
static void CloseRadioWindowForEvent(ScriptCall&)
{
    RadioWindow::GetInstance().CloseAfterSentence(true);
    RadioWindow::GetInstance().Hide();
}

/** @brief 0x140700F30 (read). */
static void SetRadioStopEnableInScriptEvent(ScriptCall& Call)
{
    RadioWindow::GetInstance().SetEndsInEvents(Call.GetInt(0) != 0);
}

// ---- the table --------------------------------------------------------------------------------------------------------------------------

static constexpr auto kCommands = std::to_array<ScriptCommand>({
    { "_CloseRadioWindow", &CloseRadioWindow },
    { "_CloseRadioWindowAfterNowSentence", &CloseRadioWindowAfterNowSentence },
    { "_CloseRadioWindowForEvent", &CloseRadioWindowForEvent },
    { "_CloseTalkWindow", &DoNothing },
    { "_CloseTalkWindowImage", &DoNothing },
    { "_ForceCloseRadioWindow", &ForceCloseRadioWindow },
    { "_SetRadio", &SetRadio },
    { "_SetRadioStopEnableInScriptEvent", &SetRadioStopEnableInScriptEvent },
    { "_SetRadioWithActor", &SetRadioWithActor },
    { "_StartRadio", &StartRadio },
});

std::span<const ScriptCommand> GetTalkCommands(void) noexcept
{
    return kCommands;
}
