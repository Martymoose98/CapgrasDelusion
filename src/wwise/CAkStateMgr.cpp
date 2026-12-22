#include "wwise/CAkStateMgr.h"

bool CAkState::SetInitialValues(AkRecordReader& Record)
{
    m_Values.resize(Record.ReadCount<uint16_t>(sizeof(uint16_t) + sizeof(float)));

    for (auto& [ParamId, Value] : m_Values)
    {
        ParamId = Record.Read<uint16_t>();
    }

    for (auto& [ParamId, Value] : m_Values)
    {
        Value = Record.Read<float>();
    }

    return Record.IsAtEnd();
}

float CAkState::Get(uint32_t ParamId) const noexcept
{
    for (const auto& [Known, Value] : m_Values)
    {
        if (Known == ParamId)
        {
            return Value;
        }
    }

    return 0.0f;
}

std::optional<uint32_t> CAkStateMgr::SetState(uint32_t GroupId, uint32_t StateId)
{
    Group& Changed = m_Groups[GroupId];

    if (Changed.m_StateId == StateId)
    {
        return std::nullopt;
    }

    uint32_t Milliseconds = Changed.m_DefaultTime;

    for (const Transition& Known : Changed.m_Times)
    {
        if (Known.m_FromId == Changed.m_StateId && Known.m_ToId == StateId)
        {
            Milliseconds = Known.m_Milliseconds;
            break;
        }
    }

    Changed.m_StateId = StateId;

    return Milliseconds;
}

uint32_t CAkStateMgr::GetState(uint32_t GroupId) const noexcept
{
    const auto Found = m_Groups.find(GroupId);

    return Found != m_Groups.end() ? Found->second.m_StateId : 0;
}

uint32_t CAkSwitchMgr::GetSwitch(uint32_t GroupId, AkGameObjectId ObjectId) const noexcept
{
    const auto Group = m_Switches.find(GroupId);

    if (Group == m_Switches.end())
    {
        return 0;
    }

    for (const AkGameObjectId Id : { ObjectId, kAkInvalidGameObject })
    {
        const auto Found = Group->second.find(Id);

        if (Found != Group->second.end())
        {
            return Found->second;
        }
    }

    return 0;
}

void CAkSwitchMgr::RemoveObject(AkGameObjectId ObjectId)
{
    for (auto& [GroupId, Switches] : m_Switches)
    {
        Switches.erase(ObjectId);
    }
}
