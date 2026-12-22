#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "wwise/AkRecordReader.h"

/** @brief The numbers of the properties used so far. The names are Wwise's. */
enum AkPropId : uint8_t
{
    AkPropId_Volume = 0,
    AkPropId_Pitch = 2,
    AkPropId_LowPass = 3,
    AkPropId_HighPass = 4,
    AkPropId_BusVolume = 5,
    AkPropId_MakeUpGain = 6,
    AkPropId_Priority = 7,               // 0 to 100
    AkPropId_PriorityDistanceOffset = 8, // what is added to it at the attenuation's radius
    AkPropId_PanLeftRight = 12,          // -100 to 100
    AkPropId_PanFrontRear = 13,          // -100: behind
    AkPropId_CenterPercent = 14,
    AkPropId_DelayTime = 15,          // milliseconds
    AkPropId_TransitionTime = 16,     // milliseconds
    AkPropId_Probability = 17,        // percent
    AkPropId_UserAuxSendVolume0 = 19, // and three more
    AkPropId_OutputBusVolume = 24,
    AkPropId_OutputBusHighPass = 25,
    AkPropId_OutputBusLowPass = 26,
    AkPropId_Loop = 58,               // how often a sound is played; 0: forever
    AkPropId_InitialDelay = 59,       // seconds
    AkPropId_AttenuationId = 70,      // an object's number
    AkPropId_SpacePercent = 71,       // how much of a sound in space is in space
};

/** @brief How the value of an action is meant. */
enum class AkValueMeaning : uint8_t
{
    Default = 0,
    Independent = 1, // the new value itself
    Offset = 2,      // on top of what it is now
};

/** @brief The properties of an object that differ from their defaults. Retail packs a count, the numbers and the values into one block. */
class AkPropBundle
{
public:
    /** @brief A count, the numbers, then the values, each a float or an integer of 32 bits. */
    void Read(AkRecordReader& Record);

    float GetFloat(AkPropId Id, float Default) const noexcept;
    int32_t GetInt(AkPropId Id, int32_t Default) const noexcept;
    bool Has(AkPropId Id) const noexcept { return Find(Id) != nullptr; }

private:
    const uint32_t* Find(AkPropId Id) const noexcept;

    std::vector<std::pair<uint8_t, uint32_t>> m_Values;
};

/** @brief Properties with a random part: each lies between two values. */
struct AkRangedProp
{
    uint8_t m_Id;
    uint32_t m_Minimum;
    uint32_t m_Maximum;
};

/** @brief A count, the numbers, then the pairs of bounds. */
void ReadRangedProps(AkRecordReader& Record, std::vector<AkRangedProp>& Props);

/** @brief Something between the bounds of a property that is a float, by chance; 0 when it has none (0x1409E1E00, read). */
float ChooseRanged(const std::vector<AkRangedProp>& Props, AkPropId Id) noexcept;

/** @brief A value with a random part (0x140A15BB0, read). */
struct AkRandomValue
{
    float m_Base = 0.0f;
    float m_Minimum = 0.0f;
    float m_Maximum = 0.0f;

    void Read(AkRecordReader& Record);
    float Choose(void) const noexcept;
};

/** @brief A node or a bus by its number: the two are counted apart. */
struct AkNodeRef
{
    uint32_t m_Id = 0; // 0: none
    bool m_bIsBus = false;

    bool operator==(const AkNodeRef&) const = default;
};
