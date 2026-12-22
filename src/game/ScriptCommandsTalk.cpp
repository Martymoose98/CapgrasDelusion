#include "game/ScriptCommands.h"

#include <array>
#include <iterator>

#include "capgras/Log.h"
#include "game/CTalkWindow.h"
#include "game/MapInfoWindow.h"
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

// ---- talks ------------------------------------------------------------------------------------------------------------------------------

/** @brief 0x140702040 (read). A negative number is for the list of choices that a script has made. */
static void SetTalk(ScriptCall& Call)
{
    if (Call.GetInt(0) < 0)
    {
        capgras::NotBuilt(0x1404E0530, "a talk of choices that the script has put together");
        return;
    }

    CTalkWindow::GetInstance().Start(Call.GetInt(0));
}

/** @brief 0x14070AC40 (read): goes on when the window is gone. */
static bool StartTalk(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x31B3;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        SetTalk(Call);
        Call.m_State.m_Step = kStep;
    }

    return CTalkWindow::GetInstance().IsOpen();
}

/** @brief 0x1407021C0 (read): the scripts have numbers of their own for the kinds of the window. */
static void SetTalkWindowSize(ScriptCall& Call)
{
    static constexpr TalkWindowKind kKinds[] = {
        TalkWindowKind::Small,         TalkWindowKind::MiddleHigh, TalkWindowKind::Large,       TalkWindowKind::Choices3,
        TalkWindowKind::Choices4,      TalkWindowKind::Choices5,   TalkWindowKind::Choices6,    TalkWindowKind::Choices7,
        TalkWindowKind::Choices8,      TalkWindowKind::Full,       TalkWindowKind::ShortChoices2,
        TalkWindowKind::FullWhite,     TalkWindowKind::FullPicture,
    };

    const auto Size = static_cast<uint32_t>(Call.GetInt(0));

    if (Size < std::size(kKinds))
    {
        CTalkWindow::GetInstance().SetWindowKind(static_cast<int32_t>(kKinds[Size]));
    }
}

// ---- information windows ----------------------------------------------------------------------------------------------------------------

static constexpr uint32_t kNewSound = 0x13;
static constexpr uint32_t kMoneySound = 0x17;

/** @brief The commands that wait for a window do so with a number of their own, but all alike. */
static bool WaitForWindow(ScriptCall& Call, int32_t RetailStep, void (*pOpen)(ScriptCall&))
{
    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        pOpen(Call);
        Call.m_State.m_Step = RetailStep;
    }

    return MapInfoWindow::GetInstance().IsOpen();
}

/** @brief 0x1406F3D90 (read). */
static void Set2DInfo(ScriptCall& Call)
{
    MapInfoWindow::GetInstance().Open(Call.GetInt(0));
}

/** @brief 0x140707370 (read). */
static bool Start2DInfo(ScriptCall& Call)
{
    static constexpr int32_t kStep = 12839;

    return WaitForWindow(Call, kStep, &Set2DInfo);
}

/** @brief The window, a thing and how many of it. 0x1406EEC70 and 0x14045F8A0 (read). */
static void PlayInfoItem(ScriptCall& Call)
{
    MapInfoWindow::GetInstance().OpenWithSound(Call.GetInt(0), std::array{ Call.GetInt(1), Call.GetInt(2) }, kNewSound);
}

/** @brief 0x1407083D0 (read). */
static bool StartInfoItem(ScriptCall& Call)
{
    static constexpr int32_t kStep = 13029;

    return WaitForWindow(Call, kStep, &PlayInfoItem);
}

/** @brief 0x1406EECF0 and 0x14045F930 (read). */
static void PlayInfoMoney(ScriptCall& Call)
{
    MapInfoWindow::GetInstance().OpenWithSound(Call.GetInt(0), std::array{ Call.GetInt(1) }, kMoneySound);
}

/** @brief 0x140708490 (read). */
static bool StartInfoMoney(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x3305;

    return WaitForWindow(Call, kStep, &PlayInfoMoney);
}

/** @brief 0x1406EED50 and 0x14045FA40 (read): it has no sound of its own. */
static void PlayInfoQuest(ScriptCall& Call)
{
    MapInfoWindow::GetInstance().Open(Call.GetInt(0), std::array{ Call.GetInt(1) });
}

/** @brief 0x140708530 (read). */
static bool StartInfoQuest(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x3325;

    return WaitForWindow(Call, kStep, &PlayInfoQuest);
}

/** @brief 0x1406E5CB0 (read). Without its picture of closing, which is one frame long anyway. */
static void Close2DInfoWindow(ScriptCall&)
{
    MapInfoWindow::GetInstance().Close();
}

// ---- the table --------------------------------------------------------------------------------------------------------------------------

static constexpr auto kCommands = std::to_array<ScriptCommand>({
    { "_Close2DInfoWindow", &Close2DInfoWindow },
    { "_CloseRadioWindow", &CloseRadioWindow },
    { "_CloseRadioWindowAfterNowSentence", &CloseRadioWindowAfterNowSentence },
    { "_CloseRadioWindowForEvent", &CloseRadioWindowForEvent },
    { "_CloseTalkWindow", &DoNothing },
    { "_CloseTalkWindowImage", &DoNothing },
    { "_ForceCloseRadioWindow", &ForceCloseRadioWindow },
    { "_PlayInfoItem", &PlayInfoItem },
    { "_PlayInfoMoney", &PlayInfoMoney },
    { "_PlayInfoQuest", &PlayInfoQuest },
    { "_Set2DInfo", &Set2DInfo },
    { "_SetRadio", &SetRadio },
    { "_SetRadioStopEnableInScriptEvent", &SetRadioStopEnableInScriptEvent },
    { "_SetRadioWithActor", &SetRadioWithActor },
    { "_SetTalk", &SetTalk },
    { "_SetTalkWindowSize", &SetTalkWindowSize },
    { "_Start2DInfo", &Start2DInfo },
    { "_StartInfoItem", &StartInfoItem },
    { "_StartInfoMoney", &StartInfoMoney },
    { "_StartInfoQuest", &StartInfoQuest },
    { "_StartRadio", &StartRadio },
    { "_StartTalk", &StartTalk },
});

std::span<const ScriptCommand> GetTalkCommands(void) noexcept
{
    return kCommands;
}
