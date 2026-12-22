#include "wwise/CAkNodeModifiers.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkModulator.h"
#include "wwise/CAkRTPCMgr.h"
#include "wwise/CAkStateMgr.h"

// ---- Reading ---------------------------------------------------------------------------------------------------------------------

std::vector<AkRtpcSubscription> ReadRtpcList(AkRecordReader& Record)
{
    static constexpr size_t kMinSize = 14;

    std::vector<AkRtpcSubscription> Curves(Record.ReadCount<uint16_t>(kMinSize));

    for (AkRtpcSubscription& Curve : Curves)
    {
        Curve.m_RtpcId = Record.Read<uint32_t>();
        Curve.m_Type = Record.Read<uint8_t>();
        Curve.m_Accumulation = Record.Read<uint8_t>();
        Curve.m_ParamId = Record.ReadVariable();
        Curve.m_CurveId = Record.Read<uint32_t>();
        Curve.m_Scaling = Record.Read<uint8_t>();
        Curve.m_Points.resize(Record.ReadCount<uint16_t>(sizeof(AkRtpcPoint)));

        for (AkRtpcPoint& Point : Curve.m_Points)
        {
            Point = Record.Read<AkRtpcPoint>();
        }

        if (Curve.m_Type != AkRtpcSubscription::kGameValue && Curve.m_Type != AkRtpcSubscription::kModulator)
        {
            capgras::NotBuilt(0x140984450, "sounds that follow a value of MIDI");
        }
    }

    return Curves;
}

void CAkNodeModifiers::ReadRtpcs(AkRecordReader& Record)
{
    m_Rtpcs = ReadRtpcList(Record);
}

void CAkNodeModifiers::ResolveModulators(const CAkIndexItem<CAkModulator>& Modulators)
{
    for (AkRtpcSubscription& Curve : m_Rtpcs)
    {
        const bool IsVolume = Curve.m_ParamId == AkParamId_Volume || Curve.m_ParamId == AkParamId_MakeUpGain;
        CAkModulator* Modulator = Curve.m_Type == AkRtpcSubscription::kModulator ? Modulators.Find(Curve.m_RtpcId) : nullptr;

        if (IsVolume && Modulator != nullptr && Modulator->CanMoveGain())
        {
            Curve.m_bIsGain = true;
            Modulator->SetMovesGain();
        }
    }
}

void CAkNodeModifiers::ReadStateChunk(AkRecordReader& Record)
{
    static constexpr size_t kPropertySize = 3;

    m_StateParams.resize(Record.CheckCount(Record.ReadVariable(), kPropertySize));

    for (uint32_t& ParamId : m_StateParams)
    {
        ParamId = Record.ReadVariable();
        Record.Skip(2 * sizeof(uint8_t)); // how values of several groups are joined, and whether it is a volume
    }

    m_StateGroups.resize(Record.CheckCount(Record.ReadVariable(), sizeof(uint32_t) + 2 * sizeof(uint8_t)));

    for (AkStateGroupChunk& Group : m_StateGroups)
    {
        Group.m_GroupId = Record.Read<uint32_t>();
        Group.m_SyncType = Record.Read<uint8_t>();
        Group.m_States.resize(Record.CheckCount(Record.ReadVariable(), 2 * sizeof(uint32_t)));

        for (auto& [StateId, InstanceId] : Group.m_States)
        {
            StateId = Record.Read<uint32_t>();
            InstanceId = Record.Read<uint32_t>();
        }
    }
}

// ---- Curves ----------------------------------------------------------------------------------------------------------------------

float AkEvaluateCurve(const std::vector<AkRtpcPoint>& Points, float Value) noexcept
{
    static constexpr uint32_t kConstant = 9;

    if (Points.empty())
    {
        return 0.0f;
    }

    // On the first point itself the curve counts already (0x140981080, read), and an S curve begins a little beside its point.
    if (Value < Points.front().m_From || Value >= Points.back().m_From)
    {
        return Value < Points.front().m_From ? Points.front().m_To : Points.back().m_To;
    }

    const auto IsBeyond = [Value](const AkRtpcPoint& Point) { return Point.m_From > Value; };
    const auto End = std::find_if(Points.begin(), Points.end(), IsBeyond);
    const AkRtpcPoint& Start = *(End - 1);

    if (Start.m_Interpolation == kConstant)
    {
        return Start.m_To;
    }

    const float Progress = (Value - Start.m_From) / (End->m_From - Start.m_From);

    return AkInterpolate(Progress, Start.m_To, End->m_To, static_cast<AkCurveInterpolation>(Start.m_Interpolation));
}

float AkScaleCurveHeight(float Height, uint8_t Scaling) noexcept
{
    static constexpr float kLoudest = 4096.0f;

    switch (Scaling)
    {
    case AkCurveScaling_Volume:
        if (std::abs(Height) >= 1.0f)
        {
            return std::copysign(kLoudest, Height);
        }

        return Height < 0.0f ? AkGainToDecibels(1.0f + Height) : -AkGainToDecibels(1.0f - Height);
    case AkCurveScaling_PowerOfTen:
        return std::pow(10.0f, Height);
    case AkCurveScaling_Decibels:
        return AkDecibelsToGain(Height);
    default:
        return Height;
    }
}

float AkRtpcSubscription::Evaluate(float Value) const noexcept
{
    return AkScaleCurveHeight(AkEvaluateCurve(m_Points, Value), m_Scaling);
}

// ---- What a property is now ------------------------------------------------------------------------------------------------------

float CAkNodeModifiers::Sum(AkPropId Prop, AkParamId Param, const AkParamContext& Context) const noexcept
{
    float Value = m_Props.GetFloat(Prop, 0.0f) + GetOffset(Prop, Context.m_ObjectId, Context.m_Tick);

    for (const AkRtpcSubscription& Curve : m_Rtpcs)
    {
        if (Curve.m_ParamId != Param)
        {
            continue;
        }

        if (Curve.m_Type == AkRtpcSubscription::kGameValue)
        {
            Value += Curve.Evaluate(Context.m_Values.GetValue(Curve.m_RtpcId, Context.m_ObjectId, Context.m_Tick));
        }
        else if (Curve.m_Type == AkRtpcSubscription::kModulator)
        {
            // 0x1409A9740 (read): what is done to the samples counts here as if the modulator were at its highest.
            static constexpr float kHighest = 1.0f;
            const float Moving = Context.m_pModulation != nullptr ? Context.m_pModulation->GetValue(Curve.m_RtpcId) : 0.0f;
            Value += Curve.Evaluate(Curve.m_bIsGain ? kHighest : Moving);
        }
    }

    if (m_bUsesStates)
    {
        for (const AkStateGroupChunk& Group : m_StateGroups)
        {
            const auto Found = Group.m_Current.find(Param);
            Value += Found != Group.m_Current.end() ? Found->second.GetValue(Context.m_Tick) : 0.0f;
        }
    }

    return Value;
}

void CAkNodeModifiers::AddTo(AkSoundParams& Params, const AkParamContext& Context) const noexcept
{
    Params.m_VolumeDb += Sum(AkPropId_Volume, AkParamId_Volume, Context) + Sum(AkPropId_MakeUpGain, AkParamId_MakeUpGain, Context);
    Params.m_PitchCents += Sum(AkPropId_Pitch, AkParamId_Pitch, Context);
    Params.m_LowPass += Sum(AkPropId_LowPass, AkParamId_LowPass, Context);
    Params.m_HighPass += Sum(AkPropId_HighPass, AkParamId_HighPass, Context);
    Params.m_MuteRatio *= GetMuteRatio(Context.m_ObjectId, Context.m_Tick);
}

void CAkNodeModifiers::AddTo(AkBusOutput& Output, const AkParamContext& Context) const noexcept
{
    Output.m_VolumeDb +=
        Sum(AkPropId_BusVolume, AkParamId_BusVolume, Context) + Sum(AkPropId_OutputBusVolume, AkParamId_OutputBusVolume, Context);
    Output.m_LowPass += Sum(AkPropId_OutputBusLowPass, AkParamId_OutputBusLowPass, Context);
    Output.m_HighPass += Sum(AkPropId_OutputBusHighPass, AkParamId_OutputBusHighPass, Context);
}

float CAkNodeModifiers::GetSendVolumeDb(uint32_t Index, const AkParamContext& Context) const noexcept
{
    return Sum(static_cast<AkPropId>(AkPropId_UserAuxSendVolume0 + Index), static_cast<AkParamId>(AkParamId_UserAuxSendVolume0 + Index),
               Context);
}

float CAkNodeModifiers::GetInitialDelay(const AkParamContext& Context) const noexcept
{
    return Sum(AkPropId_InitialDelay, AkParamId_InitialDelay, Context);
}

float CAkNodeModifiers::GetPriority(const AkParamContext& Context) const noexcept
{
    static constexpr float kDefault = 50.0f; // 0x14152EF6C (measured)

    // Sum takes 0 for what the bank does not say.
    const float Missing = m_Props.Has(AkPropId_Priority) ? 0.0f : kDefault;

    return Sum(AkPropId_Priority, AkParamId_Priority, Context) + Missing;
}

void CAkNodeModifiers::SetState(uint32_t GroupId, const CAkState* State, uint32_t Milliseconds, uint32_t Tick)
{
    for (AkStateGroupChunk& Group : m_StateGroups)
    {
        if (Group.m_GroupId != GroupId)
        {
            continue;
        }

        for (const uint32_t ParamId : m_StateParams)
        {
            CAkTransition& Value = Group.m_Current.try_emplace(ParamId, 0.0f, CAkTransition::Domain::Unmirrored).first->second;
            Value.Start(State != nullptr ? State->Get(ParamId) : 0.0f, Milliseconds, AkCurveInterpolation::Linear, Tick);
        }
    }
}

// ---- Changes by actions ----------------------------------------------------------------------------------------------------------

/** @brief The table at 0x140D2A840 says which properties are faded as a factor (measured); these are the ones in use. */
static CAkTransition::Domain GetDomain(AkPropId Prop) noexcept
{
    const bool IsVolume = Prop == AkPropId_Volume || Prop == AkPropId_BusVolume || Prop == AkPropId_MakeUpGain;

    return IsVolume ? CAkTransition::Domain::Decibels : CAkTransition::Domain::Linear;
}

void CAkNodeModifiers::SetAkProp(AkPropId Prop, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                               AkCurveInterpolation Curve, uint32_t Tick)
{
    CAkTransition& Offset = m_Offsets.try_emplace({ Prop, ObjectId }, 0.0f, GetDomain(Prop)).first->second;
    float Target = 0.0f;

    if (Meaning == AkValueMeaning::Independent)
    {
        Target = Value - m_Props.GetFloat(Prop, 0.0f);
    }
    else if (Meaning == AkValueMeaning::Offset)
    {
        // On top of where a running fade goes to, not of where it is (0x1409B48F0, read).
        Target = Offset.GetTarget() + Value;
    }

    Offset.Start(Target, Milliseconds, Curve, Tick);
}

void CAkNodeModifiers::SetMuteRatio(AkGameObjectId ObjectId, float Ratio, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick)
{
    m_MuteRatios.try_emplace(ObjectId, 1.0f).first->second.Start(Ratio, Milliseconds, Curve, Tick);
}

float CAkNodeModifiers::GetOffset(AkPropId Prop, AkGameObjectId ObjectId, uint32_t Tick) const noexcept
{
    float Sum = 0.0f;

    for (const AkGameObjectId Id : { kAkInvalidGameObject, ObjectId })
    {
        const auto Found = m_Offsets.find({ Prop, Id });
        Sum += Found != m_Offsets.end() ? Found->second.GetValue(Tick) : 0.0f;

        if (ObjectId == kAkInvalidGameObject)
        {
            break;
        }
    }

    return Sum;
}

float CAkNodeModifiers::GetMuteRatio(AkGameObjectId ObjectId, uint32_t Tick) const noexcept
{
    float Product = 1.0f;

    for (const AkGameObjectId Id : { kAkInvalidGameObject, ObjectId })
    {
        const auto Found = m_MuteRatios.find(Id);
        Product *= Found != m_MuteRatios.end() ? Found->second.GetValue(Tick) : 1.0f;

        if (ObjectId == kAkInvalidGameObject)
        {
            break;
        }
    }

    return Product;
}
