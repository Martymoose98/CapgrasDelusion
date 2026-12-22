#include "wwise/CAkRTPCMgr.h"

void CAkRTPCMgr::SetValue(uint32_t ValueId, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                          AkCurveInterpolation Curve, uint32_t Tick)
{
    const float Current = GetValue(ValueId, ObjectId, Tick);
    CAkTransition& Moving = m_Values.try_emplace({ ValueId, ObjectId }, Current, CAkTransition::Domain::Unmirrored).first->second;

    Moving.Start(Meaning == AkValueMeaning::Offset ? Moving.GetTarget() + Value : Value, Milliseconds, Curve, Tick);
}

float CAkRTPCMgr::GetValue(uint32_t ValueId, AkGameObjectId ObjectId, uint32_t Tick) const noexcept
{
    for (const AkGameObjectId Id : { ObjectId, kAkInvalidGameObject })
    {
        const auto Found = m_Values.find({ ValueId, Id });

        if (Found != m_Values.end())
        {
            return Found->second.GetValue(Tick);
        }
    }

    return GetDefault(ValueId);
}

float CAkRTPCMgr::GetDefault(uint32_t ValueId) const noexcept
{
    const auto Found = m_Defaults.find(ValueId);

    return Found != m_Defaults.end() ? Found->second : 0.0f;
}
