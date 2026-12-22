#include "wwise/CAkAttenuation.h"

#include "capgras/Log.h"

bool CAkAttenuation::SetInitialValues(AkRecordReader& Record)
{
    static constexpr size_t kConeSize = 5 * sizeof(float); // two angles, then the volume and the filters outside
    static constexpr size_t kMinTableSize = sizeof(uint8_t) + sizeof(uint16_t);

    if (Record.Read<uint8_t>() != 0)
    {
        capgras::NotBuilt(0x14097E820, "sounds that are quieter from behind");
        Record.Skip(kConeSize);
    }

    for (int8_t& Index : m_TableOf)
    {
        Index = Record.Read<int8_t>();
    }

    m_Tables.resize(Record.ReadCount<uint8_t>(kMinTableSize));

    for (Table& Entry : m_Tables)
    {
        Entry.m_Scaling = Record.Read<uint8_t>();
        Entry.m_Points.resize(Record.ReadCount<uint16_t>(sizeof(AkRtpcPoint)));

        for (AkRtpcPoint& Point : Entry.m_Points)
        {
            Point = Record.Read<AkRtpcPoint>();
        }
    }

    // Volumes become factors: from -1 to 0 they only have to be moved up, anything else is in decibels.
    for (size_t Index = 0; Index < m_Tables.size(); ++Index)
    {
        Table& Entry = m_Tables[Index];
        const auto IsIt = [this, Index](AkAttenuationCurve Kind)
        { return m_TableOf[static_cast<size_t>(Kind)] == static_cast<int>(Index); };

        if (!IsIt(AkAttenuationCurve::Volume) && !IsIt(AkAttenuationCurve::GameSendVolume) && !IsIt(AkAttenuationCurve::UserSendVolume))
        {
            continue;
        }

        if (Entry.m_Scaling == AkCurveScaling_Volume)
        {
            for (AkRtpcPoint& Point : Entry.m_Points)
            {
                Point.m_To += 1.0f;
            }

            Entry.m_Scaling = AkCurveScaling_None;
        }
        else if (Entry.m_Scaling == AkCurveScaling_None)
        {
            Entry.m_Scaling = AkCurveScaling_Decibels;
        }
    }

    if (Record.IsFine() && !ReadRtpcList(Record).empty())
    {
        capgras::NotBuilt(0x140A07CA0, "attenuations that follow a value of the game");
    }

    return Record.IsAtEnd();
}

const CAkAttenuation::Table* CAkAttenuation::Find(AkAttenuationCurve Kind) const noexcept
{
    const int8_t Index = m_TableOf[static_cast<size_t>(Kind)];

    return Index >= 0 && static_cast<size_t>(Index) < m_Tables.size() ? &m_Tables[Index] : nullptr;
}

float CAkAttenuation::Get(AkAttenuationCurve Kind, float Distance, float Missing) const noexcept
{
    const Table* Found = Find(Kind);

    return Found != nullptr ? AkScaleCurveHeight(AkEvaluateCurve(Found->m_Points, Distance), Found->m_Scaling) : Missing;
}

float CAkAttenuation::GetRadius(void) const noexcept
{
    const Table* Found = Find(AkAttenuationCurve::Volume);

    return Found != nullptr && !Found->m_Points.empty() ? Found->m_Points.back().m_From : 0.0f;
}
