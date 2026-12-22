#include "libtp/fwk/ResActionCommand.h"

#include <algorithm>
#include <span>

#include "capgras/Log.h"

namespace tp::fwk
{

void ResActionCommand::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());
    m_pParam = nullptr;

    if (!xon::IsBxon(Bytes, GetHeader().data(), sizeof(ActionCommandParam)))
    {
        return;
    }

    const auto* const pParam = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<ActionCommandParam>();

    if (pParam == nullptr || !IsWhole(*pParam, Bytes))
    {
        capgras::Log("%s holds no action commands", GetName());
        return;
    }

    m_pParam = pParam;
}

bool ResActionCommand::IsWhole(const ActionCommandParam& Param, const capgras::ByteRange& Bytes) noexcept
{
    if (!Bytes.ContainsArray(Param.m_Lists.Get(), Param.m_Count))
    {
        return false;
    }

    for (const ActionCommandList& List : std::span(Param.m_Lists.Get(), Param.m_Count))
    {
        if (!Bytes.ContainsText(List.m_Name.m_Text.Get()) || !Bytes.ContainsArray(List.m_Commands.Get(), List.m_Count))
        {
            return false;
        }

        for (const fnd::RelPtr<ActionCommand>& Command : std::span(List.m_Commands.Get(), List.m_Count))
        {
            if (!Bytes.ContainsArray(Command.Get(), 1) || Command.Get() == nullptr)
            {
                return false;
            }
        }
    }

    return true;
}

const ActionCommandList* ResActionCommand::Find(uint32_t Hash) const noexcept
{
    if (m_pParam == nullptr)
    {
        return nullptr;
    }

    const std::span Lists(m_pParam->m_Lists.Get(), m_pParam->m_Count);
    const auto Found = std::lower_bound(Lists.begin(), Lists.end(), Hash,
                                        [](const ActionCommandList& List, uint32_t Wanted) { return List.m_Name.m_Hash < Wanted; });

    return Found != Lists.end() && Found->m_Name.m_Hash == Hash ? &*Found : nullptr;
}

} // namespace tp::fwk
