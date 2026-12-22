#include "game/ScriptCommands.h"

#include <cstdlib>
#include <cstring>

#include "game/BgManager.h"
#include "game/CGameTask.h"
#include "game/CLightMan.h"
#include "game/CScriptMan.h"
#include "game/GameFlags.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "game/WindAreaSettingMan.h"

using Callbacks = ScriptCallbacks;
using Set = GameFlags::Set;

/** @brief What retail's own command does too: nothing. Its function is 0x14003CC50, a bare return, under 27 names (measured). */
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

// ---- chance -----------------------------------------------------------------------------------------------------------------------------

static constexpr int32_t kHighestRandom = 0x7FFF;

/** @brief The generator of Microsoft's C runtime, with a number of the scripts' own at 0x141209220. */
static int32_t GetRandom(void) noexcept
{
    static constexpr uint32_t kFactor = 0x343FD;
    static constexpr uint32_t kSummand = 0x269EC3;
    static constexpr uint32_t kLowBits = 16;
    static uint32_t s_Seed = 1;
    s_Seed = s_Seed * kFactor + kSummand;

    return static_cast<int32_t>(s_Seed >> kLowBits) & kHighestRandom;
}

/** @brief A whole number from the first to the last, both included. 0x1406EBE80 (read), which divides by 0 if the range is empty. */
static void GetRandI(ScriptCall& Call)
{
    const int32_t First = Call.GetInt(0);
    const int32_t Count = Call.GetInt(1) - First + 1;

    Call.Answer(Count != 0 ? First + GetRandom() % Count : First);
}

/** @brief A number from the first to the last, both included. 0x1406EBDC0 (read). */
static void GetRandF(ScriptCall& Call)
{
    static constexpr float kScale = 1.0f / static_cast<float>(kHighestRandom); // 0x140ABEBE0
    const float First = Call.GetFloat(0);

    Call.Answer(static_cast<float>(GetRandom()) * (Call.GetFloat(1) - First) * kScale + First);
}

// ---- flags and counters of the story ----------------------------------------------------------------------------------------------------

/** @brief 0x1406ED0F0 and 0x1406ED9C0 (read). */
template <Set Which>
static void IsFlag(ScriptCall& Call)
{
    Call.Answer(GameFlags::GetInstance().IsOn(Which, Call.GetInt(0)) ? 1 : 0);
}

/** @brief 0x1406E9B40, 0x140706FD0 and their opposites (read). */
template <Set Which, bool IsOn>
static void SetFlag(ScriptCall& Call)
{
    GameFlags::GetInstance().SetOn(Which, Call.GetInt(0), IsOn);
}

/** @brief From the first to the last, both included. 0x1406E9B70 (read) and those like it. */
template <Set Which, bool IsOn>
static void SetFlags(ScriptCall& Call)
{
    for (int32_t Flag = Call.GetInt(0); Flag <= Call.GetInt(1); ++Flag)
    {
        GameFlags::GetInstance().SetOn(Which, Flag, IsOn);
    }
}

/** @brief Whether all of them are on, from the first to the last; none at all is no. 0x1406ED150 (read). */
static void AreGameFlags(ScriptCall& Call)
{
    bool AreOn = Call.GetInt(0) <= Call.GetInt(1);

    for (int32_t Flag = Call.GetInt(0); Flag <= Call.GetInt(1); ++Flag)
    {
        AreOn = AreOn && GameFlags::GetInstance().IsOn(Set::Game, Flag);
    }

    Call.Answer(AreOn ? 1 : 0);
}

template <Set Which>
static void GetCounter(ScriptCall& Call)
{
    Call.Answer(GameFlags::GetInstance().GetCounter(Which, Call.GetInt(0)));
}

template <Set Which>
static void SetCounter(ScriptCall& Call)
{
    GameFlags::GetInstance().SetCounter(Which, Call.GetInt(0), Call.GetInt(1));
}

template <Set Which, int32_t Step>
static void ChangeCounter(ScriptCall& Call)
{
    GameFlags& Flags = GameFlags::GetInstance();
    Flags.SetCounter(Which, Call.GetInt(0), Flags.GetCounter(Which, Call.GetInt(0)) + Step);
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

// ---- the level --------------------------------------------------------------------------------------------------------------------------

/** @brief Parts of the level's meshes, with their collision, by their group's name. 0x14070BB00, 0x14070B9A0, 0x14015A0E0 (read). */
template <bool Shows>
static void ShowParts(ScriptCall& Call)
{
    static constexpr char kGroupName[] = "PARTS_GROUP"; // the number stands behind it
    static constexpr size_t kGroupNameLength = sizeof(kGroupName) - 1;
    static constexpr int32_t kGroupLimit = 1000;
    const char* const pName = Call.GetText(0);

    if (strncmp(pName, kGroupName, kGroupNameLength) == 0)
    {
        BgManager::GetInstance().SetPartGroupShown(static_cast<uint32_t>(atoi(pName + kGroupNameLength) % kGroupLimit), Shows);
    }
}

/** @brief A group of the level's lamps. 0x1406E3A60 and 0x1406E86B0 (read). */
template <bool IsOn>
static void SwitchLights(ScriptCall& Call)
{
    const int32_t Group = Call.GetInt(0);

    if (Group >= 0 && static_cast<size_t>(Group) < CLightMan::kGroupCount)
    {
        CLightMan::GetInstance().SetGroupOn(static_cast<uint8_t>(Group), IsOn);
    }
}

/** @brief 0x1406F4B20 (read): the wind of another area, within some seconds. */
static void SetWindArea(ScriptCall& Call)
{
    snow::WindAreaSettingMan::GetInstance().ChangeTo(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1));
}

/** @brief A group of the level's effects. 0x140706EF0 and 0x140707140 (read). */
template <bool IsOn>
static void SwitchEffects(ScriptCall& Call)
{
    const uint32_t Group = static_cast<uint32_t>(Call.GetInt(0)); // a negative one is too large, as in retail
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if constexpr (IsOn)
    {
        Effects.StartGroup(Group);
    }
    else
    {
        Effects.StopGroup(Group);
    }
}

// ---- the player -------------------------------------------------------------------------------------------------------------------------

/** @brief One of the three numbers of the player's place; 0 without a player. 0x1406EBBA0 (read) and the two like it. */
template <float tp::K_MATH::CVector::*Axis>
static void GetPlayerPosition(ScriptCall& Call)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    Call.Answer(pPlayer != nullptr ? pPlayer->GetPosition().*Axis : 0.0f);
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

/** @brief 0x1406EB210 (read): the number of the point where the player came in. */
static void GetLastPhaseInPoint(ScriptCall& Call)
{
    Call.Answer(CScriptMan::GetInstance().GetEntrance());
}

using Kind = Callbacks::Kind;

static constexpr ScriptCommand kPhaseCommands[] = {
    // Those that are empty in retail as well, as far as a script calls them.
    { "_CloseEquipWeapon", &DoNothing },
    { "_CloseGameOverScreen", &DoNothing },
    { "_DebugPrint", &DoNothing },
    { "_Load2DInfo", &DoNothing },
    { "_LoadCaption", &DoNothing },
    { "_LoadRadio", &DoNothing },
    { "_LoadRadio2", &DoNothing },
    { "_LoadTalk", &DoNothing },
    { "_LoadTalk2", &DoNothing },
    { "_OpenGameOverScreen", &DoNothing },
    { "_ReleaseMemory", &DoNothing },
    { "_SnowDebugLog", &DoNothing },
    { "_StopEventTimer", &DoNothing },

    { "_Wait", &Wait },
    { "_Wait1Frame", &Wait1Frame },
    { "_WaitForce", &WaitForce },

    { "_GetRandF", &GetRandF },
    { "_GetRandI", &GetRandI },

    { "_GameCounterDec", &ChangeCounter<Set::Game, -1> },
    { "_GameCounterInc", &ChangeCounter<Set::Game, 1> },
    { "_GameFlagOff", &SetFlag<Set::Game, false> },
    { "_GameFlagOn", &SetFlag<Set::Game, true> },
    { "_GameFlagsOff", &SetFlags<Set::Game, false> },
    { "_GameFlagsOn", &SetFlags<Set::Game, true> },
    { "_GetGameCounter", &GetCounter<Set::Game> },
    { "_GetSnowGameCounter", &GetCounter<Set::Snow> },
    { "_IsGameFlag", &IsFlag<Set::Game> },
    { "_IsGameFlags", &AreGameFlags },
    { "_IsSnowGameFlag", &IsFlag<Set::Snow> },
    { "_SetGameCounter", &SetCounter<Set::Game> },
    { "_SetSnowGameCounter", &SetCounter<Set::Snow> },
    { "_SnowGameCounterDec", &ChangeCounter<Set::Snow, -1> },
    { "_SnowGameCounterInc", &ChangeCounter<Set::Snow, 1> },
    { "_SnowGameFlagOff", &SetFlag<Set::Snow, false> },
    { "_SnowGameFlagOn", &SetFlag<Set::Snow, true> },
    { "_SnowGameFlagsOff", &SetFlags<Set::Snow, false> },
    { "_SnowGameFlagsOn", &SetFlags<Set::Snow, true> },

    { "_AddScriptTimerPause", &AddTimerPause },
    { "_GetPauseMode", &GetPauseMode },
    { "_PauseOff", &PauseOff },
    { "_PauseOn", &PauseOn },
    { "_RemoveScriptTimerPause", &RemoveTimerPause },

    { "_ActivateLightWithGroup", &SwitchLights<true> },
    { "_DeactivateLightWithGroup", &SwitchLights<false> },
    { "_SetActiveArea", &SetWindArea },
    { "_SnowCreateEnvironmentEffect", &SwitchEffects<true> },
    { "_SnowRemoveEnvironmentEffect", &SwitchEffects<false> },
    { "_TerrainPartsInvisible", &ShowParts<false> },
    { "_TerrainPartsVisible", &ShowParts<true> },

    { "_GetPlayerPosX", &GetPlayerPosition<&tp::K_MATH::CVector::m_X> },
    { "_GetPlayerPosY", &GetPlayerPosition<&tp::K_MATH::CVector::m_Y> },
    { "_GetPlayerPosZ", &GetPlayerPosition<&tp::K_MATH::CVector::m_Z> },

    { "_AddInvalidTrapAreaNo", &DisableArea },
    { "_DisablePerfectCallbackExecute", &SetCallbacksDuringCalls<false> },
    { "_EnablePerfectCallbackExecute", &SetCallbacksDuringCalls<true> },
    { "_RemoveAllInvalidTrapAreaNo", &EnableAllAreas },
    { "_RemoveCallbackFromId", &RemoveCallback },
    { "_RemoveCallbackFromIds", &RemoveCallbacks },
    { "_RemoveCallbackFromName", &RemoveCallbackByName },
    { "_RemoveInvalidTrapAreaNo", &EnableArea },
    { "_SetCallbackArgs1", &SetCallbackArguments },
    { "_SetCallbackArgs2", &SetCallbackArguments },
    { "_SetCallbackArgs3", &SetCallbackArguments },
    { "_SetCallbackArgs4", &SetCallbackArguments },
    { "_SetGlobalTimerCallback", &SetCallback<Kind::RealTimer> },
    { "_SetMessageCallback", &SetCallback<Kind::Message> },
    { "_SetTimerCallback", &SetCallback<Kind::Timer> },
    { "_SetTrapInCallback", &SetEnterArea },
    { "_SetTrapInCallback2", &SetEnterAreaFromOutside },
    { "_SetTrapOutCallback", &SetCallback<Kind::LeaveArea> },

    { "_ChangeMap", &ChangeMap },
    { "_GetLastPhaseInPoint", &GetLastPhaseInPoint },
    { "_LoadMap", &LoadMap },
};

std::span<const ScriptCommand> GetPhaseCommands(void) noexcept
{
    return kPhaseCommands;
}
