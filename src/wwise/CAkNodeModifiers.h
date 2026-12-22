#pragma once

#include <map>
#include <utility>

#include "wwise/AkPropBundle.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkTransition.h"

/** @brief How the value of an action is meant. */
enum class AkValueMeaning : uint8_t
{
    Default = 0,
    Independent = 1, // the new value itself
    Offset = 2,      // on top of what it is now
};

/**
 * @brief What actions have changed on a node or a bus while the game runs, for everything or for one object. After Wwise's CAkSIS
 * (0x1409D1800, 0x1409F8B90, 0x1409D4BC0 and 0x1409D4E10, read). Each change is a distance from the bank's value, and can be faded.
 */
class CAkNodeModifiers
{
public:
    /** @param ObjectId kAkInvalidGameObject for everything */
    void SetAkProp(AkPropId Prop, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                 AkCurveInterpolation Curve, uint32_t Tick);
    void SetMuteRatio(AkGameObjectId ObjectId, float Ratio, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick);

    /** @brief The changes for everything and for that object together (inferred: read only where they are set). */
    float GetOffset(AkPropId Prop, AkGameObjectId ObjectId, uint32_t Tick) const noexcept;
    float GetMuteRatio(AkGameObjectId ObjectId, uint32_t Tick) const noexcept;

    void SetUsesStates(bool IsUsed) noexcept { m_bUsesStates = IsUsed; }
    bool UsesStates(void) const noexcept { return m_bUsesStates; }

    AkPropBundle m_Props; // the bank's own values

private:
    using Key = std::pair<AkPropId, AkGameObjectId>;

    std::map<Key, CAkTransition> m_Offsets;
    std::map<AkGameObjectId, CAkTransition> m_MuteRatios;
    bool m_bUsesStates = true;
};
