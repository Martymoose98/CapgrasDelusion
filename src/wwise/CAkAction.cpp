#include "wwise/CAkAction.h"

#include <algorithm>

#include "capgras/Log.h"
#include "wwise/CAkAudioMgr.h"
#include "wwise/CAkContainers.h"

std::unique_ptr<CAkAction> CAkAction::Create(uint32_t Id, uint16_t Type)
{
    switch (static_cast<AkActionKind>(Type >> 8))
    {
    case AkActionKind::Play:
        return std::make_unique<CAkActionPlay>(Id, Type);
    case AkActionKind::Stop:
    case AkActionKind::Pause:
    case AkActionKind::Resume:
        return std::make_unique<CAkActionStopPauseResume>(Id, Type);
    case AkActionKind::Mute:
    case AkActionKind::Unmute:
        return std::make_unique<CAkActionMute>(Id, Type);
    case AkActionKind::SetPitch:
    case AkActionKind::ResetPitch:
        return std::make_unique<CAkActionSetAkProp>(Id, Type, AkPropId_Pitch);
    case AkActionKind::SetVolume:
    case AkActionKind::ResetVolume:
        return std::make_unique<CAkActionSetAkProp>(Id, Type, AkPropId_Volume);
    case AkActionKind::SetBusVolume:
    case AkActionKind::ResetBusVolume:
        return std::make_unique<CAkActionSetAkProp>(Id, Type, AkPropId_BusVolume);
    case AkActionKind::SetLowPass:
    case AkActionKind::ResetLowPass:
        return std::make_unique<CAkActionSetAkProp>(Id, Type, AkPropId_LowPass);
    case AkActionKind::SetHighPass:
    case AkActionKind::ResetHighPass:
        return std::make_unique<CAkActionSetAkProp>(Id, Type, AkPropId_HighPass);
    case AkActionKind::UseState:
    case AkActionKind::UnuseState:
        return std::make_unique<CAkActionUseState>(Id, Type);
    case AkActionKind::SetGameParameter:
    case AkActionKind::ResetGameParameter:
        return std::make_unique<CAkActionSetGameParameter>(Id, Type);
    case AkActionKind::SetState:
    case AkActionKind::SetSwitch:
        return std::make_unique<CAkActionSetGroup>(Id, Type);
    case AkActionKind::PlayEvent:
        return std::make_unique<CAkActionPlayEvent>(Id, Type);
    default:
        // Bypassing effects, breaking loops, triggers, seeking, releasing and resetting playlists: none of the game's banks has one.
        capgras::NotBuilt(0x1409EB9B0, "a sound action that no bank of the game has");
        return nullptr;
    }
}

bool CAkAction::SetInitialValues(AkRecordReader& Record)
{
    m_Target.m_Id = Record.Read<uint32_t>();
    m_Target.m_bIsBus = Record.Read<uint8_t>() != 0;
    m_Props.Read(Record);
    ReadRangedProps(Record, m_RangedProps);
    SetActionParams(Record);

    return Record.IsAtEnd();
}

void CAkAction::ReadCurve(AkRecordReader& Record)
{
    static constexpr uint8_t kCurveMask = 0x1F;

    m_Curve = static_cast<AkCurveInterpolation>(Record.Read<uint8_t>() & kCurveMask);
}

int32_t CAkAction::GetRanged(AkPropId Id) const noexcept
{
    int32_t Value = m_Props.GetInt(Id, 0);

    for (const AkRangedProp& Prop : m_RangedProps)
    {
        if (Prop.m_Id == Id)
        {
            const auto Minimum = static_cast<int32_t>(Prop.m_Minimum);
            const int32_t Range = static_cast<int32_t>(Prop.m_Maximum) - Minimum;
            Value += Minimum + (Range != 0 ? static_cast<int32_t>(AkRandom() * Range + 0.5) : 0); // 0x1409DCB10 (read)
        }
    }

    return Value;
}

uint32_t CAkAction::GetDelayFrames(void) const noexcept
{
    const int64_t Milliseconds = std::max(GetRanged(AkPropId_DelayTime), 0);

    return static_cast<uint32_t>(Milliseconds * kAkSampleRate / kAkMillisecondsPerSecond);
}

uint32_t CAkAction::GetTransitionTime(void) const noexcept
{
    return static_cast<uint32_t>(std::max(GetRanged(AkPropId_TransitionTime), 0));
}

// ---- Play ------------------------------------------------------------------------------------------------------------------------

void CAkActionPlay::SetActionParams(AkRecordReader& Record)
{
    ReadCurve(Record);
    m_BankId = Record.Read<uint32_t>();
}

void CAkActionPlay::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    static constexpr float kAlways = 100.0f;

    const float Probability = m_Props.GetFloat(AkPropId_Probability, kAlways);

    if (Probability == 0.0f || (Probability != kAlways && AkRandom() * kAlways > Probability))
    {
        return;
    }

    AkPlayParams Params;
    Params.m_Cause = Pending;
    Params.m_FadeTime = GetTransitionTime();
    Params.m_FadeCurve = GetCurve();
    Engine.PlayNode(GetTarget(), Params);
}

// ---- Acting on what is there -----------------------------------------------------------------------------------------------------

/** @brief The curve, the kind's own part, and a list of what is left out (0x140A17DE0, read). */
void CAkActionActive::SetActionParams(AkRecordReader& Record)
{
    ReadCurve(Record);
    SetActionSpecificParams(Record);
    m_Exceptions.resize(Record.CheckCount(Record.ReadVariable(), sizeof(uint32_t) + sizeof(uint8_t)));

    for (AkNodeRef& Exception : m_Exceptions)
    {
        Exception.m_Id = Record.Read<uint32_t>();
        Exception.m_bIsBus = Record.Read<uint8_t>() != 0;
    }
}

void CAkActionStopPauseResume::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    AkActionParams Params;
    Params.m_Kind = GetKind();
    Params.m_pObject = Pending.m_pObject.get();
    Params.m_TransitionTime = GetTransitionTime();
    Params.m_Curve = GetCurve();
    Params.m_bIsMaster = (m_Flags & kIsMaster) != 0;

    switch (GetScope())
    {
    case AkActionScope::Element:
    case AkActionScope::ElementOfObject:
        Params.m_Target = GetTarget();
        break;
    case AkActionScope::All:
    case AkActionScope::AllOfObject:
        Params.m_pExceptions = &m_Exceptions;
        break;
    default:
        return;
    }

    Engine.ExecuteOnSounds(Params);
    Engine.ExecuteOnPending(Params);
}

void CAkActionMute::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    if (CAkNodeModifiers* Modifiers = Engine.FindModifiers(GetTarget()))
    {
        const float Ratio = GetKind() == AkActionKind::Mute ? 0.0f : 1.0f;
        Modifiers->SetMuteRatio(Pending.GetObjectId(), Ratio, GetTransitionTime(), GetCurve(), Engine.GetTick());
    }
}

void CAkActionSetAkProp::SetActionSpecificParams(AkRecordReader& Record)
{
    m_Meaning = Record.Read<AkValueMeaning>();
    m_Value.Read(Record);
}

/** @brief The odd kinds take a change back: they set an offset of nothing. */
void CAkActionSetAkProp::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    if (GetScope() != AkActionScope::Element && GetScope() != AkActionScope::ElementOfObject)
    {
        capgras::NotBuilt(0x140A203B0, "taking back the changes of all sounds at once");
        return;
    }

    if (CAkNodeModifiers* Modifiers = Engine.FindModifiers(GetTarget()))
    {
        const AkActionKind Kind = GetKind();
        const bool IsReset = Kind == AkActionKind::ResetPitch || Kind == AkActionKind::ResetVolume ||
                             Kind == AkActionKind::ResetBusVolume || Kind == AkActionKind::ResetLowPass ||
                             Kind == AkActionKind::ResetHighPass;

        Modifiers->SetAkProp(m_Prop, Pending.GetObjectId(), IsReset ? AkValueMeaning::Default : m_Meaning,
                             IsReset ? 0.0f : m_Value.Choose(), GetTransitionTime(), GetCurve(), Engine.GetTick());
    }
}

void CAkActionSetGameParameter::SetActionSpecificParams(AkRecordReader& Record)
{
    m_bBypassesTransition = Record.Read<uint8_t>() != 0;
    m_Meaning = Record.Read<AkValueMeaning>();
    m_Value.Read(Record);
}

void CAkActionSetGameParameter::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    const uint32_t Milliseconds = m_bBypassesTransition ? 0 : GetTransitionTime();
    CAkRTPCMgr& Values = Engine.GetRTPCMgr();

    if (GetKind() == AkActionKind::SetGameParameter)
    {
        Values.SetValue(GetTarget().m_Id, Pending.GetObjectId(), m_Meaning, m_Value.Choose(), Milliseconds, GetCurve(), Engine.GetTick());
    }
    else
    {
        Values.ResetValue(GetTarget().m_Id, Pending.GetObjectId(), Milliseconds, GetCurve(), Engine.GetTick());
    }
}

// ---- States, switches and events ---------------------------------------------------------------------------------------------------

void CAkActionSetGroup::SetActionParams(AkRecordReader& Record)
{
    m_GroupId = Record.Read<uint32_t>();
    m_ValueId = Record.Read<uint32_t>();
}

void CAkActionSetGroup::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    if (GetKind() == AkActionKind::SetState)
    {
        Engine.SetState(m_GroupId, m_ValueId);
    }
    else if (Pending.m_pObject)
    {
        Engine.GetSwitchMgr().SetSwitch(m_GroupId, Pending.GetObjectId(), m_ValueId);
    }
}

void CAkActionUseState::Execute(CAkAudioMgr& Engine, const AkPendingAction&)
{
    if (CAkNodeModifiers* Modifiers = Engine.FindModifiers(GetTarget()))
    {
        Modifiers->SetUsesStates(GetKind() == AkActionKind::UseState);
    }
}

void CAkActionPlayEvent::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    Engine.EnqueueActionsOf(GetTarget().m_Id, Pending.m_PlayingId, Pending.m_pObject);
}
