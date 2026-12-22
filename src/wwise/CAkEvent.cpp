#include "wwise/CAkEvent.h"

bool CAkEvent::SetInitialValues(AkRecordReader& Record)
{
    m_Actions.resize(Record.CheckCount(Record.ReadVariable(), sizeof(uint32_t)));

    for (uint32_t& ActionId : m_Actions)
    {
        ActionId = Record.Read<uint32_t>();
    }

    return Record.IsAtEnd();
}
