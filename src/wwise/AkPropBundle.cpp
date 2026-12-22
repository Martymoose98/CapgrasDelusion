#include "wwise/AkPropBundle.h"

#include <bit>

#include "wwise/AkTypes.h"

void AkPropBundle::Read(AkRecordReader& Record)
{
    m_Values.resize(Record.ReadCount<uint8_t>(sizeof(uint8_t) + sizeof(uint32_t)));

    for (auto& [Id, Value] : m_Values)
    {
        Id = Record.Read<uint8_t>();
    }

    for (auto& [Id, Value] : m_Values)
    {
        Value = Record.Read<uint32_t>();
    }
}

const uint32_t* AkPropBundle::Find(AkPropId Id) const noexcept
{
    for (const auto& [Known, Value] : m_Values)
    {
        if (Known == Id)
        {
            return &Value;
        }
    }

    return nullptr;
}

float AkPropBundle::GetFloat(AkPropId Id, float Default) const noexcept
{
    const uint32_t* Value = Find(Id);

    return Value != nullptr ? std::bit_cast<float>(*Value) : Default;
}

int32_t AkPropBundle::GetInt(AkPropId Id, int32_t Default) const noexcept
{
    const uint32_t* Value = Find(Id);

    return Value != nullptr ? static_cast<int32_t>(*Value) : Default;
}

void ReadRangedProps(AkRecordReader& Record, std::vector<AkRangedProp>& Props)
{
    Props.resize(Record.ReadCount<uint8_t>(sizeof(uint8_t) + 2 * sizeof(uint32_t)));

    for (AkRangedProp& Prop : Props)
    {
        Prop.m_Id = Record.Read<uint8_t>();
    }

    for (AkRangedProp& Prop : Props)
    {
        Prop.m_Minimum = Record.Read<uint32_t>();
        Prop.m_Maximum = Record.Read<uint32_t>();
    }
}

float ChooseRanged(const std::vector<AkRangedProp>& Props, AkPropId Id) noexcept
{
    for (const AkRangedProp& Prop : Props)
    {
        if (Prop.m_Id == Id)
        {
            const auto Minimum = std::bit_cast<float>(Prop.m_Minimum);
            const float Range = std::bit_cast<float>(Prop.m_Maximum) - Minimum;

            return Minimum + (Range != 0.0f ? static_cast<float>(AkRandom() * Range) : 0.0f);
        }
    }

    return 0.0f;
}

void AkRandomValue::Read(AkRecordReader& Record)
{
    m_Base = Record.Read<float>();
    m_Minimum = Record.Read<float>();
    m_Maximum = Record.Read<float>();
}

float AkRandomValue::Choose(void) const noexcept
{
    const float Range = m_Maximum - m_Minimum;

    return m_Base + m_Minimum + (Range != 0.0f ? static_cast<float>(AkRandom() * Range) : 0.0f);
}
