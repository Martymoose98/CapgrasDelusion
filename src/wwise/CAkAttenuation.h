#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "wwise/AkRecordReader.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkNodeModifiers.h"

/** @brief What distance does to a sound, in the order of the record. */
enum class AkAttenuationCurve : uint8_t
{
    Volume,         // of the sound itself
    GameSendVolume, // of what it sends where the game says
    UserSendVolume, // of what it sends where the bank says
    LowPass,
    HighPass,
    Spread, // 0 to 100
    Focus,  // 0 to 100
    Count,
};

/**
 * @brief Curves over the distance, shared by the sounds that name it. After Wwise's class of that name: 0x140A075B0 and 0x140A07900 (read).
 * The game's have no cones and follow no values.
 */
class CAkAttenuation final : public CAkIndexable
{
public:
    explicit CAkAttenuation(uint32_t Id) noexcept : CAkIndexable(Id) {}

    bool SetInitialValues(AkRecordReader& Record);

    bool Has(AkAttenuationCurve Kind) const noexcept { return Find(Kind) != nullptr; }

    /** @brief A curve's height; volumes are factors, 0 to 1. @param Missing what it is without a curve */
    float Get(AkAttenuationCurve Kind, float Distance, float Missing) const noexcept;

    /** @brief The distance at which the volume's curve ends; 0 without one. */
    float GetRadius(void) const noexcept;

private:
    struct Table
    {
        uint8_t m_Scaling = 0;
        std::vector<AkRtpcPoint> m_Points;
    };

    const Table* Find(AkAttenuationCurve Kind) const noexcept;

    std::vector<Table> m_Tables;
    std::array<int8_t, static_cast<size_t>(AkAttenuationCurve::Count)> m_TableOf = {}; // +0xD8; -1: none
};
