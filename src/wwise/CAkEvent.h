#pragma once

#include <cstdint>
#include <vector>

#include "wwise/AkRecordReader.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkParameterNodeBase.h"

/** @brief What an action does: the upper half of its type. The lower half says on which objects. */
enum class AkActionKind : uint8_t
{
    Stop = 0x01,
    Pause = 0x02,
    Resume = 0x03,
    Play = 0x04,
    SetState = 0x12,
    SetGameParameter = 0x13,
    SetSwitch = 0x19,
    PostEvent = 0x21,
};

/** @brief A list of actions. After Wwise's class of that name. */
class CAkEvent final : public CAkIndexable
{
public:
    using CAkIndexable::CAkIndexable;

    /** @brief 0x1409D6310 (read). */
    bool SetInitialValues(AkRecordReader& Record);
    const std::vector<uint32_t>& GetActions(void) const noexcept { return m_Actions; }

private:
    std::vector<uint32_t> m_Actions;
};

/**
 * @brief One thing an event does. After Wwise's class of that name, which has a class below it for every kind; ours keeps what the kinds
 * that are built need, and the others only their common part.
 */
class CAkAction final : public CAkIndexable
{
public:
    CAkAction(uint32_t Id, uint16_t Type) noexcept : CAkIndexable(Id), m_Type(Type) {}

    /** @brief The type is in front of it in the record. 0x1409EC090 (read), then slot 8 of the kind's class. */
    bool SetInitialValues(AkRecordReader& Record);

    AkActionKind GetKind(void) const noexcept { return static_cast<AkActionKind>(m_Type >> 8); }
    uint32_t GetTargetId(void) const noexcept { return m_TargetId; }
    uint32_t GetStateGroupId(void) const noexcept { return m_StateGroupId; }
    uint32_t GetStateId(void) const noexcept { return m_StateId; }

private:
    uint16_t m_Type; // +0x34
    uint32_t m_TargetId = 0;
    bool m_bTargetsBus = false;
    AkPropBundle m_Props; // delay and fade, in milliseconds; retail turns the delay into samples here
    std::vector<AkRangedProp> m_RangedProps;
    uint32_t m_StateGroupId = 0;
    uint32_t m_StateId = 0;
};
