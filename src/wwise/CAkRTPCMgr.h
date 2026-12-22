#pragma once

#include <map>
#include <unordered_map>
#include <utility>

#include "wwise/AkPropBundle.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkTransition.h"

/**
 * @brief The values the game gives to the engine by name, such as volumes: for everything, or for one object. After Wwise's class of that
 * name, at 0x145227DE0. "RTPC" is Wwise's word for a property that follows such a value.
 */
class CAkRTPCMgr
{
public:
    /** @brief What a value is as long as nobody has set it. 0x140988DD0 (read at its caller). */
    void SetDefault(uint32_t ValueId, float Default) { m_Defaults[ValueId] = Default; }

    /**
     * @brief Moves a value, for one object or, with kAkInvalidGameObject, for everything. 0x140989090 and 0x140988E40 (read).
     *
     * A first fade does not mirror its curve on the way down, one that replaces another does (0x140984D60, read).
     */
    void SetValue(uint32_t ValueId, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                  AkCurveInterpolation Curve, uint32_t Tick);

    /** @brief Back to the default. 0x140987DF0 (inferred from its callers). */
    void ResetValue(uint32_t ValueId, AkGameObjectId ObjectId, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick)
    {
        SetValue(ValueId, ObjectId, AkValueMeaning::Independent, GetDefault(ValueId), Milliseconds, Curve, Tick);
    }

    /** @brief The object's own, else that for everything, else the default. 0x1409A9740 (read). */
    float GetValue(uint32_t ValueId, AkGameObjectId ObjectId, uint32_t Tick) const noexcept;

private:
    float GetDefault(uint32_t ValueId) const noexcept;

    std::unordered_map<uint32_t, float> m_Defaults;
    std::map<std::pair<uint32_t, AkGameObjectId>, CAkTransition> m_Values;
};
