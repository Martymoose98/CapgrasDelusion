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

bool CAkAction::SetInitialValues(AkRecordReader& Record)
{
    m_TargetId = Record.Read<uint32_t>();
    m_bTargetsBus = Record.Read<uint8_t>() != 0;
    m_Props.Read(Record);
    m_RangedProps.resize(Record.ReadCount<uint8_t>(sizeof(uint8_t) + 2 * sizeof(uint32_t)));

    for (AkRangedProp& Prop : m_RangedProps)
    {
        Prop.m_Id = Record.Read<uint8_t>();
    }

    for (AkRangedProp& Prop : m_RangedProps)
    {
        Prop.m_Minimum = Record.Read<uint32_t>();
        Prop.m_Maximum = Record.Read<uint32_t>();
    }

    if (GetKind() == AkActionKind::SetState)
    {
        m_StateGroupId = Record.Read<uint32_t>();
        m_StateId = Record.Read<uint32_t>();
    }

    return Record.IsFine();
}
