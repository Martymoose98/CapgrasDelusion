#pragma once

#include <optional>
#include <unordered_map>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkIndexable.h"

/** @brief The properties of a node in one state: each is added to the node's own. 0x140A08A80 (read). */
class CAkState final : public CAkIndexable
{
public:
    using CAkIndexable::CAkIndexable;

    /** @brief A count, numbers of 16 bits as RTPCs use them, then the values. */
    bool SetInitialValues(AkRecordReader& Record);

    float Get(uint32_t ParamId) const noexcept;

private:
    std::vector<std::pair<uint32_t, float>> m_Values;
};

/**
 * @brief Which state each group of states is in, and how long a change takes. After Wwise's class of that name, at 0x145227E28
 * (0x140983050 and 0x1409BC690, read). A group that nobody has set is in state 0, "none".
 */
class CAkStateMgr
{
public:
    void SetDefaultTransitionTime(uint32_t GroupId, uint32_t Milliseconds) { m_Groups[GroupId].m_DefaultTime = Milliseconds; }
    void AddTransition(uint32_t GroupId, uint32_t FromId, uint32_t ToId, uint32_t Milliseconds)
    {
        m_Groups[GroupId].m_Times.push_back({ FromId, ToId, Milliseconds });
    }

    /** @brief How long the change takes; nothing when the group is in that state already. */
    std::optional<uint32_t> SetState(uint32_t GroupId, uint32_t StateId);
    uint32_t GetState(uint32_t GroupId) const noexcept;

private:
    struct Transition
    {
        uint32_t m_FromId;
        uint32_t m_ToId;
        uint32_t m_Milliseconds;
    };

    struct Group
    {
        uint32_t m_StateId = 0;
        uint32_t m_DefaultTime = 0;
        std::vector<Transition> m_Times;
    };

    std::unordered_map<uint32_t, Group> m_Groups;
};

/** @brief The switches of the game's objects. After Wwise's class of that name, at 0x145227E10 (0x1409AF890 and 0x1409AF3A0, read). */
class CAkSwitchMgr
{
public:
    /** @param ObjectId kAkInvalidGameObject for all that have no own */
    void SetSwitch(uint32_t GroupId, AkGameObjectId ObjectId, uint32_t SwitchId) { m_Switches[GroupId][ObjectId] = SwitchId; }

    /** @brief The object's own, else the one for all, else 0. */
    uint32_t GetSwitch(uint32_t GroupId, AkGameObjectId ObjectId) const noexcept;

    void RemoveObject(AkGameObjectId ObjectId);

private:
    std::unordered_map<uint32_t, std::unordered_map<AkGameObjectId, uint32_t>> m_Switches;
};
