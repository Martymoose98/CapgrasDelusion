#include "game/InputManager.h"
#include "game/ScriptCommands.h"

#include <array>
#include <iterator>

#include "capgras/Log.h"
#include "game/CActorHumanNpc.h"
#include "game/CCaptionText.h"
#include "game/CScriptMan.h"
#include "game/CTalkWindow.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/RadioWindow.h"
#include "game/ScriptActors.h"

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
        CTalkWindow::GetInstance().StartChoices();
        return;
    }

    CTalkWindow::GetInstance().Start(Call.GetInt(0));
}

/** @brief 0x1407020F0 (read). */
static void SetTalkSelectTitle(ScriptCall& Call)
{
    CTalkWindow::GetInstance().SetChoiceTitle(Call.GetInt(0));
}

/** @brief 0x140702090 (read). */
static void SetTalkSelectItem(ScriptCall& Call)
{
    CTalkWindow::GetInstance().AddChoice(Call.GetInt(0), Call.GetInt(1));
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

/**
 * @brief What somebody says: their number, which of their two talks (1 is a number of the radio, for when the player comes by), and the talk;
 * a negative one takes it away. 0x1406F9270 (read).
 */
static void SetEventActionTalk(ScriptCall& Call)
{
    CActorHumanNpc* const pPerson = ScriptActors::GetInstance().FindPerson(Call.GetInt(0));
    const int32_t Slot = Call.GetInt(1);
    const int32_t Talk = Call.GetInt(2);

    if (pPerson == nullptr || Slot < 0 || Slot >= CActorHumanNpc::kTalkCount)
    {
        return;
    }

    const bool IsFar = CTalkWindow::GetInstance().GetReach(Talk) == TalkRecord::Reach::Far;
    pPerson->SetTalk(Slot, Talk, IsFar ? CActorHumanNpc::kFarShowDistance : CActorHumanNpc::kShowDistance);

    // For whoever looks for somebody to talk to.
    if (Talk >= 0)
    {
        const tp::K_MATH::CVector Place = pPerson->GetPosition();
        capgras::Log("person %d at (%.2f %.2f %.2f) says %s %d", Call.GetInt(0), Place.m_X, Place.m_Y, Place.m_Z,
                     Slot == 0 ? "talk" : "radio", Talk);
    }
}

/** @brief The function gets the number of the person and the two values behind its name. 0x14019C3E0 (read). */
static void SetPersonCallback(ScriptCall& Call, size_t FunctionPlace, float ShowDistance)
{
    CActorHumanNpc* const pPerson = ScriptActors::GetInstance().FindPerson(Call.GetInt(0));
    const int32_t Slot = Call.GetInt(1);

    if (pPerson == nullptr || Slot < 0 || Slot >= CActorHumanNpc::kTalkCount)
    {
        return;
    }

    CActorHumanNpc::TalkCallback New;
    New.m_Function = Call.GetText(FunctionPlace);
    New.m_Arguments.Add(Call.GetInt(0));
    New.m_Arguments[1] = Call.m_Arguments[FunctionPlace + 1];
    New.m_Arguments[2] = Call.m_Arguments[FunctionPlace + 2];
    New.m_Arguments.m_Count = 3;
    pPerson->SetTalkCallback(Slot, New, ShowDistance);

    // An empty name only takes away what was there.
    if (!New.m_Function.empty())
    {
        const tp::K_MATH::CVector Place = pPerson->GetPosition();
        capgras::Log("person %d at (%.2f %.2f %.2f) calls %s", Call.GetInt(0), Place.m_X, Place.m_Y, Place.m_Z, New.m_Function.c_str());
    }
}

/** @brief A person, which of their two occasions, a function and two values for it. 0x1406F9170 (read). */
static void SetEventActionCallback(ScriptCall& Call)
{
    SetPersonCallback(Call, 2, CActorHumanNpc::kShowDistance);
}

/** @brief The same with a kind before the function: 1 is seen from far away. 0x1406F9060 (read); what 2 changes was not. */
static void SetEventActionCallback2(ScriptCall& Call)
{
    SetPersonCallback(Call, 3, Call.GetInt(2) == 1 ? CActorHumanNpc::kFarShowDistance : CActorHumanNpc::kShowDistance);
}

/** @brief 0x1406E8AA0 and 0x1406E8A20 (read), which send different messages. */
static void EndEventAction(ScriptCall& Call)
{
    if (CActorHumanNpc* const pPerson = ScriptActors::GetInstance().FindPerson(Call.GetInt(0)))
    {
        pPerson->SetBusy(false);
    }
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

/** @brief A page about playing that the player has not seen, and the window that says so. 0x1407085D0 with 0x14045F9B0 (read). */
static void PlayInfoTutorial(ScriptCall& Call)
{
    static constexpr int32_t kFirst = 2000;
    static constexpr int32_t kLast = 2127;
    const int32_t Tutorial = Call.GetInt(1);

    if (Tutorial >= kFirst && Tutorial <= kLast)
    {
        GameProgress::GetInstance().SetTutorialSeen(Tutorial - kFirst);
        MapInfoWindow::GetInstance().OpenWithSound(Call.GetInt(0), std::array{ Tutorial }, kNewSound);
    }
}

static bool StartInfoTutorial(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x3345;

    return WaitForWindow(Call, kStep, &PlayInfoTutorial);
}

/** @brief What the tags in the next windows stand for, one after the other. 0x140706BE0 and 0x1406E5C70 (read). */
static void AddWindowParameter(ScriptCall& Call) { MapInfoWindow::GetInstance().AddParameter(Call.GetInt(0)); }
static void ClearWindowParameters(ScriptCall&) { MapInfoWindow::GetInstance().ClearParameters(); }

/** @brief 0x1406E5CB0 (read). Without its picture of closing, which is one frame long anyway. */
static void Close2DInfoWindow(ScriptCall&)
{
    MapInfoWindow::GetInstance().Close();
}

// ---- captions ---------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406F85A0 (read). */
static void SetCaption(ScriptCall& Call)
{
    ScriptCaptions::GetInstance().Start(Call.GetInt(0));
}

/** @brief 0x140707660 (read). */
static bool StartCaption(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x3243;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        SetCaption(Call);
        Call.m_State.m_Step = kStep;
    }

    return ScriptCaptions::GetInstance().IsPlaying();
}

/** @brief (caption, seconds): the same, but not longer than that. 0x1407076D0 (read). */
static bool StartCaptionWithEnd(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x326C;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        SetCaption(Call);
        Call.m_Kept[0].Set(Call.GetFloat(1));
        Call.m_State.m_Step = kStep;
    }

    const float Left = Call.m_Kept[0].GetFloat();
    Call.m_Kept[0].Set(Left - CScriptMan::GetInstance().GetDeltaSeconds());

    if (ScriptCaptions::GetInstance().IsPlaying() && Left <= 0.0f)
    {
        ScriptCaptions::GetInstance().CloseAll();
    }

    return ScriptCaptions::GetInstance().IsPlaying();
}

/** @brief 0x1406E5D10 and 0x1400B9B20 (read at its callers). */
static void CloseCaptionWindow(ScriptCall& Call)
{
    ScriptCaptions::GetInstance().Close(Call.GetInt(0) != 0);
}

/** @brief The black belts above and below the picture. 0x1406EE3C0 and 0x1400CCEE0 (read). */
static void OpenCaptionBoard(ScriptCall&)
{
    ScriptCaptions::GetInstance().GetBoard().Open(false);
}

/** @brief 0x1406E5D00 (read). */
static void CloseCaptionBoardOnlyBelt(ScriptCall&)
{
    ScriptCaptions::GetInstance().GetBoard().Close(false);
}

/** @brief With the note about skipping, and what is written over the whole picture. 0x1406E5CF0 and 0x1400CC380 (read). */
static void CloseCaptionBoard(ScriptCall&)
{
    ScriptCaptions& Captions = ScriptCaptions::GetInstance();
    Captions.GetBoard().Close(false);
    Captions.GetBoard().HideSkipNote();
    Captions.ClosePicture();
}

/** @brief 0x1406F85D0 (read). */
static void SetCaptionBoardVisible(ScriptCall& Call)
{
    ScriptCaptions::GetInstance().GetBoard().SetBeltsShown(Call.GetInt(0) != 0);
}

// ---- pages about playing ----------------------------------------------------------------------------------------------------------------

/** @brief The page, by its number among the information windows, which begin with these. 0x140702B10 (read). */
static void SetTutorial(ScriptCall& Call)
{
    static constexpr int32_t kFirstWindow = 2000;

    GameProgress::GetInstance().SetTutorialSeen(Call.GetInt(0) - kFirstWindow);
}

/** @brief 0x1406EDB10 (read): scripts have another page for the keyboard. */
static void IsUserOperateWithPad(ScriptCall& Call)
{
    Call.Answer(InputManager::GetInstance().IsPadInUse() ? 1 : 0);
}

// ---- what the menu says about the next step ---------------------------------------------------------------------------------------------

static void SetNextStep(int32_t Text, int32_t Item, uint8_t Count)
{
    GameSaveData& Data = GameProgress::GetInstance().GetData();
    Data.m_NextStepText = Text;
    Data.m_NextStepItem = Item;
    Data.m_NextStepItemCount = Count;

    capgras::NotBuilt(0x140660650, "what a step of the story changes besides: its place in a list of 151");
}

/** @brief 0x140700AD0 (read). */
static void SetQstTextId(ScriptCall& Call)
{
    static constexpr int32_t kNoItem = -1;

    SetNextStep(Call.GetInt(0), kNoItem, 0);
}

/** @brief The text, a thing and how many of it. 0x140700B30 (read). */
static void SetQstTextItem(ScriptCall& Call)
{
    SetNextStep(Call.GetInt(0), Call.GetInt(1), static_cast<uint8_t>(Call.GetInt(2)));
}

// ---- the table --------------------------------------------------------------------------------------------------------------------------

static constexpr auto kCommands = std::to_array<ScriptCommand>({
    { "_Close2DInfoWindow", &Close2DInfoWindow },
    { "_CloseCaptionBoard", &CloseCaptionBoard },
    { "_CloseCaptionBoardOnlyBelt", &CloseCaptionBoardOnlyBelt },
    { "_CloseCaptionWindow", &CloseCaptionWindow },
    { "_CloseRadioWindow", &CloseRadioWindow },
    { "_CloseRadioWindowAfterNowSentence", &CloseRadioWindowAfterNowSentence },
    { "_CloseRadioWindowForEvent", &CloseRadioWindowForEvent },
    { "_CloseTalkWindow", &DoNothing },
    { "_CloseTalkWindowImage", &DoNothing },
    { "_EndEventActionCallback", &EndEventAction },
    { "_EndEventActionTalk", &EndEventAction },
    { "_ForceCloseRadioWindow", &ForceCloseRadioWindow },
    { "_IsUserOperateWithPad", &IsUserOperateWithPad },
    { "_OpenCaptionBoard", &OpenCaptionBoard },
    { "_PlayInfoItem", &PlayInfoItem },
    { "_PlayInfoMoney", &PlayInfoMoney },
    { "_PlayInfoQuest", &PlayInfoQuest },
    { "_Set2DInfo", &Set2DInfo },
    { "_SetCaption", &SetCaption },
    { "_SetCaptionBoardVisible", &SetCaptionBoardVisible },
    { "_SetEventActionCallback", &SetEventActionCallback },
    { "_SetEventActionCallback2", &SetEventActionCallback2 },
    { "_SetEventActionTalk", &SetEventActionTalk },
    { "_SetQSTTextId", &SetQstTextId },
    { "_SetQSTTextItem", &SetQstTextItem },
    { "_SetRadio", &SetRadio },
    { "_SetRadioStopEnableInScriptEvent", &SetRadioStopEnableInScriptEvent },
    { "_SetRadioWithActor", &SetRadioWithActor },
    { "_SetTalk", &SetTalk },
    { "_SetTalkSelectItem", &SetTalkSelectItem },
    { "_SetTalkSelectTitle", &SetTalkSelectTitle },
    { "_SetTalkWindowSize", &SetTalkWindowSize },
    { "_SetTutorial", &SetTutorial },
    { "_Start2DInfo", &Start2DInfo },
    { "_StartCaption", &StartCaption },
    { "_StartCaptionWithEndTime", &StartCaptionWithEnd },
    { "_StartInfoItem", &StartInfoItem },
    { "_StartInfoMoney", &StartInfoMoney },
    { "_StartInfoQuest", &StartInfoQuest },
    { "_StartInfoTutorial", &StartInfoTutorial },
    { "_SetWindowTagParam", &AddWindowParameter },
    { "_ClearWindowTagParam", &ClearWindowParameters },
    { "_StartRadio", &StartRadio },
    { "_StartTalk", &StartTalk },

    // 0x140702120 (read): at its end the second one keeps their motion, as all do here.
    { "_SetTalkUniqeActorNotChangeEndTalkMotion", &SetTalk },
});

std::span<const ScriptCommand> GetTalkCommands(void) noexcept
{
    return kCommands;
}
