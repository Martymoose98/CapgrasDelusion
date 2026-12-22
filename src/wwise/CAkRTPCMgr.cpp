#include "wwise/CAkRTPCMgr.h"

#include "wwise/CAkListener.h"

void CAkRTPCMgr::SetValue(uint32_t ValueId, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                          AkCurveInterpolation Curve, uint32_t Tick)
{
    const float Current = GetValue(ValueId, ObjectId, Tick);
    CAkTransition& Moving = m_Values.try_emplace({ ValueId, ObjectId }, Current, CAkTransition::Domain::Unmirrored).first->second;

    Moving.Start(Meaning == AkValueMeaning::Offset ? Moving.GetTarget() + Value : Value, Milliseconds, Curve, Tick);
}

void CAkRTPCMgr::SetPlace(AkGameObjectId ObjectId, const AkVector& Place, uint32_t Tick)
{
    for (const auto& [ValueId, Kind] : m_BuiltIns)
    {
        const float Value = Kind == AkBuiltInParam::Distance  ? CAkListener::GetDistance(Place)
                            : Kind == AkBuiltInParam::Azimuth ? CAkListener::GetAzimuth(Place)
                                                              : CAkListener::GetElevation(Place);

        SetValue(ValueId, ObjectId, AkValueMeaning::Independent, Value, 0, AkCurveInterpolation::Linear, Tick);
    }
}

void CAkRTPCMgr::RemoveObject(AkGameObjectId ObjectId)
{
    std::erase_if(m_Values, [ObjectId](const auto& Entry) { return Entry.first.second == ObjectId; });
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
