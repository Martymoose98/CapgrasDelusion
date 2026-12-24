#include "game/ScriptCommands.h"

#include <cmath>
#include <memory>
#include <numbers>

#include "game/ActionTargetMarkers.h"
#include "game/ActionTargets.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/GameApplication.h"
#include "game/GameProgress.h"
#include "game/GameRandom.h"
#include "game/MenuInput.h"
#include "game/PlayableManager.h"

/** @brief Commands about the script itself: what it waits for, how long, and which script comes next. */

using Callbacks = ScriptCallbacks;
using Kind = Callbacks::Kind;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

/**
 * @brief What retail's own command does too: nothing. Its function is 0x14003CC50, a bare return, under 27 names (measured), or one that
 * takes its numbers and forgets them: 0x1406F9390, 0x1406F2090 and 0x1406E5E80 (read), once about the light of the older engine. What
 * 0x140701920 writes (0x14435AFB4 and 0x14435AFB8, how far shadows go) nothing reads (measured).
 */
static void DoNothing(ScriptCall&) {}

// ---- waits ------------------------------------------------------------------------------------------------------------------------------

/** @brief Counts the seconds in its argument down. Retail's step is the number of the line in its source, 1775 or 1798. */
static bool CountDown(ScriptCall& Call, int32_t RetailStep, bool StandsStill)
{
    ScriptValue& Left = Call.m_Kept[0];

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Left.Set(Call.GetFloat(0));
    }

    if (Left.GetFloat() <= 0.0f)
    {
        return false;
    }

    if (!StandsStill)
    {
        Left.Set(Left.GetFloat() - CScriptMan::GetInstance().GetDeltaSeconds());
    }

    Call.m_State.m_Step = RetailStep;

    return true;
}

/** @brief 0x14070BDA0 (read). */
static bool Wait(ScriptCall& Call)
{
    static constexpr int32_t kStep = 1775;

    return CountDown(Call, kStep, (CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Timers) != 0);
}

/** @brief 0x14070BFC0 (read): goes on when the timers stand still. */
static bool WaitForce(ScriptCall& Call)
{
    static constexpr int32_t kStep = 1798;

    return CountDown(Call, kStep, false);
}

/** @brief 0x14070BD30 (read). It puts the time of the frame into its answers too, which no script takes. */
static bool Wait1Frame(ScriptCall& Call)
{
    static constexpr int32_t kStep = 1821;
    const bool IsFirst = Call.m_State.m_Step == ScriptState::kStart;
    Call.m_State.m_Step = kStep;

    return IsFirst;
}

/** @brief The buttons for "yes" and "no". Not built: a third one, the logical button 0x100. In 0x14070BEA0 (read). */
static bool IsAnyKeyPressed(void) noexcept
{
    const ScriptCallbacks::Frame& Now = CScriptMan::GetInstance().GetFrame();

    return ((Now.m_Decide | Now.m_Cancel) & BUTTON_PRESSED) != 0;
}

/** @brief 0x14070BEA0 and 0x14070BF30 (read): the same twice. */
static bool WaitAnyKey(ScriptCall&)
{
    return !IsAnyKeyPressed();
}

/** @brief A button or the time, whichever comes first. 0x14070C560 (read). */
static bool WaitTimeOrKey(ScriptCall& Call)
{
    static constexpr int32_t kStep = 1910;

    return CountDown(Call, kStep, (CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Timers) != 0) && !IsAnyKeyPressed();
}

/** @brief A clock for the scripts, in whole seconds. It begins at 0 and never stands still. 0x1407083B0 and 0x1406EB0B0 (read). */
static void StartGlobalTime(ScriptCall&)
{
    CScriptMan::GetInstance().StartGlobalTime();
}

static void GetGlobalTime(ScriptCall& Call)
{
    Call.Answer(static_cast<int32_t>(CScriptMan::GetInstance().GetGlobalSeconds()));
}

/** @brief 0x1406ED500 (read): never. A viewer of the developers' for the scenes gave a name here once (inferred from the command's). */
static void IsMatchEventViewerName(ScriptCall& Call)
{
    Call.Answer(0);
}

// ---- chance -----------------------------------------------------------------------------------------------------------------------------

/** @brief A whole number from the first to the last, both included. 0x1406EBE80 (read), which divides by 0 if the range is empty. */
static void GetRandI(ScriptCall& Call)
{
    const int32_t First = Call.GetInt(0);
    const int32_t Count = Call.GetInt(1) - First + 1;

    Call.Answer(Count != 0 ? First + GameRandom::Get() % Count : First);
}

/** @brief A number from the first to the last, both included. 0x1406EBDC0 (read). */
static void GetRandF(ScriptCall& Call)
{
    static constexpr float kScale = 1.0f / static_cast<float>(GameRandom::kGreatest); // 0x140ABEBE0
    const float First = Call.GetFloat(0);

    Call.Answer(static_cast<float>(GameRandom::Get()) * (Call.GetFloat(1) - First) * kScale + First);
}

// ---- pauses -----------------------------------------------------------------------------------------------------------------------------

/** @brief The seven kinds of pause that scripts ask for by number. 0x1406EE710 (read); what the bits stop is known for two of them. */
static void PauseOn(ScriptCall& Call)
{
    // Of the last five retail names the bits that go on, and works these out.
    static constexpr uint32_t kBits[] = { 0x7FF, 0x010, 0x48F, 0x481, 0x480, 0x081, 0x080 };
    const auto Kind = static_cast<uint32_t>(Call.GetInt(0));

    if (Kind < std::size(kBits))
    {
        CScriptMan::GetInstance().SetPause(kBits[Kind]);
    }
}

/** @brief 0x1406EE700 (read). */
static void PauseOff(ScriptCall&)
{
    CScriptMan::GetInstance().SetPause(0);
}

/** @brief 0x1406EB630 (read). */
static void GetPauseMode(ScriptCall& Call)
{
    Call.Answer(static_cast<int32_t>(CScriptMan::GetInstance().GetPause()));
}

/** @brief 0x1406E43D0 and 0x1406F18A0 (read). */
static void AddTimerPause(ScriptCall&)
{
    CScriptMan& Scripts = CScriptMan::GetInstance();
    Scripts.SetPause(Scripts.GetPause() | CScriptMan::Pause_Timers);
}

static void RemoveTimerPause(ScriptCall&)
{
    CScriptMan& Scripts = CScriptMan::GetInstance();
    Scripts.SetPause(Scripts.GetPause() & ~static_cast<uint32_t>(CScriptMan::Pause_Timers));
}

// ---- what a script waits for ------------------------------------------------------------------------------------------------------------

/**
 * @brief A function to call when something happens: its name, a number to take it back by, whether it stays, then what it is about.
 * 0x140702650, 0x1406FB420, 0x140702970, 0x140702A40, 0x1406FDFD0 and more of them (read).
 */
static void AddCallback(ScriptCall& Call, Callbacks::Kind Kind, const Callbacks::Values& Values)
{
    Callbacks::GetInstance().Add(Call.GetText(0), Call.GetInt(1), Kind, static_cast<Callbacks::Mode>(Call.GetInt(2)), Values,
                                 CScriptMan::GetInstance().GetFrame());
}

template <Callbacks::Kind Kind>
static void SetCallback(ScriptCall& Call)
{
    AddCallback(Call, Kind, { Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5), 0.0f });
}

/**
 * @brief Where the player has to go to leave a place: its number, a direction in degrees, how far beyond the edge, and how far to the side.
 * 0x1406EAD10 (read). Without it the scripts that send the player back at the edge of a map stopped, with everything on hold.
 */
static void GetWayOutOfArea(ScriptCall& Call)
{
    const float Angle = Call.GetFloat(1) * kRadiansPerDegree;
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const tp::K_MATH::CVector From = pPlayer != nullptr ? pPlayer->GetPosition() : tp::K_MATH::CVector{};
    const tp::K_MATH::CVector Goal =
        ScriptCallbacks::GetInstance().FindWayOut(Call.GetInt(0), From, { sinf(Angle), 0.0f, cosf(Angle) }, Call.GetFloat(2));

    Call.Answer(Goal.m_X);
    Call.m_Answers.Add(Goal.m_Y);
    Call.m_Answers.Add(Goal.m_Z);
}

/** @brief 0x140702970 (read): whoever is there already counts as somebody who comes in. */
static void SetEnterArea(ScriptCall& Call)
{
    AddCallback(Call, Callbacks::Kind::EnterArea, { Call.GetFloat(3), 0.0f, 0.0f, 0.0f });
}

/** @brief 0x1407028A0 (read): does not. */
static void SetEnterAreaFromOutside(ScriptCall& Call)
{
    AddCallback(Call, Callbacks::Kind::EnterArea, { Call.GetFloat(3), 1.0f, 0.0f, 0.0f });
}

/** @brief When no more than so many are left of a group, or of all groups from one to another. 0x1406F4D60 and 0x1406F4F20 (read). */
static void SetGroupCallback(ScriptCall& Call)
{
    AddCallback(Call, Callbacks::Kind::ActorsDead, { 0.0f, Call.GetFloat(3), Call.GetFloat(4), 0.0f });
}

static void SetGroupsCallback(ScriptCall& Call)
{
    AddCallback(Call, Callbacks::Kind::GroupsDead, { 0.0f, Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) });
}

/** @brief When the part of its life that somebody still has is so large: a comparison and a value. 0x1406F5220 (read). */
static void SetLifeCallback(ScriptCall& Call)
{
    AddCallback(Call, Callbacks::Kind::ActorLife, { 0.0f, Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) });
}

/** @brief Degrees from straight ahead into the cosine that ActionTarget wants; a negative angle allows all. */
static float GetLeastFacing(float Degrees) noexcept
{
    return Degrees < 0.0f ? -1.0f : cosf(Degrees * kRadiansPerDegree);
}

/** @brief The part that both commands below have in common: from the distances on. */
static void AddActionTarget(ScriptCall& Call, const tp::K_MATH::CMatrix& Place, size_t First)
{
    static constexpr float kReachUp = 2.0f; // 0x140D4F098
    static constexpr int32_t kUsualSymbol = 15;

    ActionTarget New;
    New.m_Id = Call.GetInt(1);
    New.m_bStaysAfterUse = static_cast<Callbacks::Mode>(Call.GetInt(2)) == Callbacks::Mode::Always;
    New.m_Place = Place;
    New.m_ShowDistance = Call.GetFloat(First);
    New.m_Reach = Call.GetFloat(First + 1);
    New.m_ReachUp = kReachUp;
    New.m_LeastPlayerFacing = GetLeastFacing(Call.GetFloat(First + 2));
    New.m_LeastFacing = GetLeastFacing(Call.GetFloat(First + 3));
    New.m_MarkerHeight = Call.GetFloat(First + 4);
    New.m_Symbol = Call.GetInt(First + 5) != 0 ? Call.GetInt(First + 5) : kUsualSymbol;

    // Without a function there is a marker, and nothing happens.
    if (Call.GetText(0)[0] != '\0')
    {
        AddCallback(Call, Kind::ActionTarget, {});
    }

    ActionTargets::GetInstance().Add(New);
}

/** @brief A place where the player can press the button: where it is and which way it looks. 0x1406F4540 (read). */
static void SetActionTarget(ScriptCall& Call)
{
    static constexpr size_t kPlace = 3;
    static constexpr size_t kAngle = 6;
    static constexpr size_t kFirstDistance = 7;

    tp::K_MATH::CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(kAngle) * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(kPlace), Call.GetFloat(kPlace + 1), Call.GetFloat(kPlace + 2) });
    AddActionTarget(Call, Place, kFirstDistance);
}

/** @brief The same at a point of the map's table. 0x1406F4110 (read). */
static void SetActionTargetAtPoint(ScriptCall& Call)
{
    static constexpr size_t kPoint = 3;
    static constexpr size_t kFirstDistance = 4;

    if (tp::K_MATH::CMatrix Place; CScriptMan::GetInstance().FindPoint(Call.GetInt(kPoint), Place))
    {
        AddActionTarget(Call, Place, kFirstDistance);
    }
}

/** @brief When the player's own life is so: 0x1406FF9F0 (read). */
static void SetPlayerLifeCallback(ScriptCall& Call)
{
    static constexpr float kThePlayer = -1.0f;

    AddCallback(Call, Callbacks::Kind::ActorLife, { 0.0f, kThePlayer, Call.GetFloat(3), Call.GetFloat(4) });
}

/** @brief 0x1406F1640 (read). */
static void RemoveAllCallbacks(ScriptCall&)
{
    Callbacks::GetInstance().ClearCallbacks();
}

/** @brief 0x14070BC90 and 0x14070BC80 (read). */
template <bool DoCount>
static void SetAreasCount(ScriptCall&)
{
    Callbacks::GetInstance().SetAreasCount(DoCount);
}

/** @brief 0x1406F1660, 0x1406F1690 and 0x1406F16F0 (read). */
static void RemoveCallback(ScriptCall& Call)
{
    Callbacks::GetInstance().Remove(Call.GetInt(0));
}

static void RemoveCallbacks(ScriptCall& Call)
{
    for (int32_t Id = Call.GetInt(0); Id <= Call.GetInt(1); ++Id)
    {
        Callbacks::GetInstance().Remove(Id);
    }
}

static void RemoveCallbackByName(ScriptCall& Call)
{
    Callbacks::GetInstance().Remove(Call.GetText(0));
}

/** @brief 0x1406F73D0 (read), one function under four names: the callback's number is the first thing its function gets. */
static void SetCallbackArguments(ScriptCall& Call)
{
    Callbacks::GetInstance().SetArguments(Call.GetInt(0), Call.m_Arguments);
}

/** @brief 0x1406E4150, 0x1406F17A0 and 0x1406F1620 (read). */
static void DisableArea(ScriptCall& Call)
{
    Callbacks::GetInstance().DisableArea(Call.GetInt(0));
}

static void EnableArea(ScriptCall& Call)
{
    Callbacks::GetInstance().EnableArea(Call.GetInt(0));
}

static void EnableAllAreas(ScriptCall&)
{
    Callbacks::GetInstance().EnableAllAreas();
}

/** @brief 0x1406E8830 (read) and its opposite: what happens counts while a function of the script runs, too. */
template <bool AreOn>
static void SetCallbacksDuringCalls(ScriptCall&)
{
    CScriptMan::GetInstance().GetPhase().SetCallbacksDuringCalls(AreOn);
}

// ---- maps -------------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406EDF30 (read). A second name, which nothing that was read uses, is left out. */
static void LoadMap(ScriptCall& Call)
{
    CGameTask::GetInstance().LoadMap(Call.GetText(0), CScriptMan::GetInstance().GetEntrance());
}

/** @brief 0x1406E5550 (read): the script that comes next, and the point where the player comes in. */
static void ChangeMap(ScriptCall& Call)
{
    CScriptMan::GetInstance().ChangeMap(Call.GetText(0), Call.GetInt(1));
}

/** @brief 0x1406EB210 and 0x1406EBF60 (read): the number of the point where the player came in, which is also a save point's. */
static void GetEntrance(ScriptCall& Call)
{
    Call.Answer(CScriptMan::GetInstance().GetEntrance());
}

/** @brief 0x1406EB550 (read). */
static void GetNextPhase(ScriptCall& Call)
{
    Call.Answer(static_cast<const char*>(GameProgress::GetInstance().GetData().m_Phase));
}

/** @brief 0x1406FE750 and 0x1406FE790 (read): what a save goes on with. The map that is there stays. */
static void SetNextPhase(ScriptCall& Call)
{
    CScriptMan::GetInstance().SetNextPhase(Call.GetText(0), CScriptMan::GetInstance().GetEntrance());
}

static void SetNextPhaseAndEntrance(ScriptCall& Call)
{
    CScriptMan::GetInstance().SetNextPhase(Call.GetText(0), Call.GetInt(1));
}

/** @brief 0x1406F34C0 and 0x1406F34D0 (read): the same map from its beginning. The script of the game treats both alike. */
template <bool IsQuick>
static void RestartPhase(ScriptCall&)
{
    CScriptMan::GetInstance().RestartPhase(IsQuick);
}

/** @brief The game is over, and the title comes. 0x1406F3500 with 0x14041E9B0 (read). */
static void ReturnToTitle(ScriptCall&)
{
    CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::Title);
}

/** @brief The player has fallen and is put back: everybody hears of it. 0x1406EE230 with 0x1403B11D0 (read). */
static void AnnounceFall(ScriptCall& Call)
{
    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        Actor->HandleMessage({ .m_Number = ActorMessage::kPlayerFell, .m_Value = Call.GetInt(0) });
    }
}

/** @brief Until the player has come down. 0x14070C4C0 (read). */
static bool WaitForGround(ScriptCall&)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    return pPlayer != nullptr && pPlayer->IsInAir();
}

/** @brief 0x1406F4030 (read). */
static void SetActionMarkerColours(ScriptCall& Call)
{
    using Colours = ActionTargetMarkers::Colours;

    const auto Which = static_cast<Colours>(Call.GetInt(0));
    ActionTargetMarkers::GetInstance().SetColours(Which == Colours::Lighter || Which == Colours::Darker ? Which : Colours::Usual);
}

/** @brief 0x1406F4080 and 0x1406F9030 (read). */
static void SetActionMarkerLimit(ScriptCall& Call) { ActionTargetMarkers::GetInstance().SetScriptLimit(Call.GetFloat(0)); }
static void UseActionMarkerLimit(ScriptCall& Call) { ActionTargetMarkers::GetInstance().UseScriptLimit(Call.GetInt(0) != 0); }

/** @brief A frame counts for as long as it took, however long: a camera's way goes with a piece of music. 0x140701120 (read). */
static void SetRealTime(ScriptCall& Call) { GameApplication::SetRealTime(Call.GetInt(0) != 0); }

static constexpr ScriptCommand kFlowCommands[] = {
    { "_SetActionMarkerMaxScale", &SetActionMarkerLimit },
    { "_SetEnableScriptActionMarkerScale", &UseActionMarkerLimit },
    { "_SetRealTimePassSecFlag", &SetRealTime },
    { "_SetActionMarkerColorType", &SetActionMarkerColours },
    // Those that are empty in retail as well, as far as a script calls them.
    { "_CloseEquipWeapon", &DoNothing },
    { "_CloseSpriteForPri", &DoNothing },
    { "_CloseTargetMark", &DoNothing },
    { "_OpenSpriteForPri", &DoNothing },
    { "_SetAutoShadowDensityEnable", &DoNothing },
    { "_SetShadowDistance", &DoNothing },
    { "_CloseGameOverScreen", &DoNothing },
    { "_DebugPrint", &DoNothing },
    { "_Load2DInfo", &DoNothing },
    { "_LoadCaption", &DoNothing },
    { "_LoadCaption2", &DoNothing }, // 0x140417D70 (read): one more name on a list of files; ours reads all of them
    { "_LoadRadio", &DoNothing },
    { "_LoadRadio2", &DoNothing },
    { "_LoadTalk", &DoNothing },
    { "_LoadTalk2", &DoNothing },
    { "_OpenGameOverScreen", &DoNothing },
    { "_ReleaseMemory", &DoNothing },
    { "_ResetFixSHLight", &DoNothing },
    { "_SetActiveSHLight", &DoNothing },
    { "_SetCurrentQuestId", &DoNothing },
    { "_SetDrawDestinationArrow", &DoNothing },
    { "_SetFixSHLight", &DoNothing },
    { "_SnowDebugLog", &DoNothing },
    { "_StopEventTimer", &DoNothing },
    { "_UpdateCurrentQuest", &DoNothing },

    { "_Wait", &Wait },
    { "_Wait1Frame", &Wait1Frame },
    { "_WaitForce", &WaitForce },
    { "_WaitPlayerOnGround", &WaitForGround },
    { "_NoticeRestartInFall", &AnnounceFall },
    { "_ReturnTitle", &ReturnToTitle },
    { "_WaitAnyKey", &WaitAnyKey },
    { "_WaitAnyKeyForce", &WaitAnyKey },
    { "_WaitTimeKey", &WaitTimeOrKey },
    { "_GetGlobalTimeCount", &GetGlobalTime },
    { "_StartGlobalTimeCount", &StartGlobalTime },
    { "_IsMatchEventViewerName", &IsMatchEventViewerName },
    { "_GetRandF", &GetRandF },
    { "_GetRandI", &GetRandI },
    { "_AddScriptTimerPause", &AddTimerPause },
    { "_GetPauseMode", &GetPauseMode },
    { "_PauseOff", &PauseOff },
    { "_PauseOn", &PauseOn },
    { "_RemoveScriptTimerPause", &RemoveTimerPause },
    { "_AddInvalidTrapAreaNo", &DisableArea },
    { "_DisablePerfectCallbackExecute", &SetCallbacksDuringCalls<false> },
    { "_EnablePerfectCallbackExecute", &SetCallbacksDuringCalls<true> },
    { "_RemoveAllInvalidTrapAreaNo", &EnableAllAreas },
    { "_RemoveCallbackAll", &RemoveAllCallbacks },
    { "_RemoveCallbackFromId", &RemoveCallback },
    { "_RemoveCallbackFromIds", &RemoveCallbacks },
    { "_RemoveCallbackFromName", &RemoveCallbackByName },
    { "_RemoveInvalidTrapAreaNo", &EnableArea },
    { "_SetActionTargetToPointCallback", &SetActionTargetAtPoint },
    { "_SetActionTargetToWorldCallback", &SetActionTarget },
    { "_SetActorCallback", &SetGroupCallback },
    { "_SetActorGroupCallback", &SetGroupsCallback },
    { "_SetActorLifeCallback", &SetLifeCallback },
    { "_SetCallbackArgs1", &SetCallbackArguments },
    { "_SetCallbackArgs2", &SetCallbackArguments },
    { "_SetCallbackArgs3", &SetCallbackArguments },
    { "_SetCallbackArgs4", &SetCallbackArguments },
    { "_SetGlobalTimerCallback", &SetCallback<Kind::RealTimer> },
    { "_SetItemCountCallback", &SetCallback<Kind::ItemCount> },
    { "_SetMessageCallback", &SetCallback<Kind::Message> },
    { "_SetTimerCallback", &SetCallback<Kind::Timer> },
    { "_SetCameraTrapInCallback", &SetCallback<Kind::CameraEntersArea> },
    { "_SetPadInputCallback", &SetCallback<Kind::PadInput> },
    { "_SetPlayerLifeCallback", &SetPlayerLifeCallback },
    { "_SetPlayerMoveCallback", &SetCallback<Kind::PlayerMoves> },
    { "_TrapCallbackOff", &SetAreasCount<false> },
    { "_TrapCallbackOn", &SetAreasCount<true> },
    { "_GetEscapeSeekPositionFromArea", &GetWayOutOfArea },
    { "_SetTrapInCallback", &SetEnterArea },
    { "_SetTrapInCallback2", &SetEnterAreaFromOutside },
    { "_SetTrapOutCallback", &SetCallback<Kind::LeaveArea> },
    { "_ChangeMap", &ChangeMap },
    { "_GetLastPhaseInPoint", &GetEntrance },
    { "_GetNextPhase", &GetNextPhase },
    { "_GetSavePointUniqId", &GetEntrance },
    { "_LoadMap", &LoadMap },
    { "_RestartPhase", &RestartPhase<false> },
    { "_RestartPhaseQuick", &RestartPhase<true> },
    { "_SetNextPhase", &SetNextPhase },
    { "_SetNextPhaseScript", &SetNextPhaseAndEntrance },
};

std::span<const ScriptCommand> GetFlowCommands(void) noexcept
{
    return kFlowCommands;
}
