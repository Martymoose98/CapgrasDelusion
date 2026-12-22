#include "wwise/CAkNodeModifiers.h"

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
