#pragma once

#include <cstdint>
#include <vector>

#include "wwise/AkRecordReader.h"
#include "wwise/CAkIndexable.h"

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
