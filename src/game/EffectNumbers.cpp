#include "game/EffectNumbers.h"

#include <cstring>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

void EffectNumbers::Load(void)
{
    if (!m_Pack)
    {
        m_Pack = tp::fwk::ResourceManager::GetInstance().Load("param/effect/effect_number_table");
    }
}

template <typename Table>
static void FindIn(const tp::res::ResourcePack& Pack, const char* FileName, const char* EffectName, std::vector<uint32_t>& Numbers)
{
    const auto* const File = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(FileName)));
    const EffectNumberTable* const Source = File != nullptr ? File->GetPayload<Table>() : nullptr;

    if (Source == nullptr)
    {
        return;
    }

    const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());

    if (!Bytes.ContainsArray(Source->m_Rows.Get(), Source->m_Count))
    {
        return;
    }

    for (uint32_t Index = 0; Index < Source->m_Count; ++Index)
    {
        const EffectNumberTable::Row& Row = Source->m_Rows.Get()[Index];
        const char* const Name = Row.m_Name.Get();
        const bool bCounts = Row.m_Number >= 0 && static_cast<uint32_t>(Row.m_Number) < EffectNumbers::kNumberCount && Row.m_bLocked == 0;

        if (bCounts && Name != nullptr && Bytes.ContainsText(Name) && strcmp(Name, EffectName) == 0)
        {
            Numbers.push_back(static_cast<uint32_t>(Row.m_Number));
        }
    }
}

std::vector<uint32_t> EffectNumbers::Find(const char* EffectName) const
{
    std::vector<uint32_t> Numbers;

    if (IsReady())
    {
        FindIn<SnowEftNumTable>(*m_Pack, "effect_num_table.bxon", EffectName, Numbers);
        FindIn<SnowStageEftNumTable>(*m_Pack, "stage_effect_num_table.bxon", EffectName, Numbers);
        FindIn<SnowEventEftNumTable>(*m_Pack, "event_com_effect_num_table.bxon", EffectName, Numbers);
        FindIn<SnowEventUniqueEftNumTable>(*m_Pack, "eid_effect_num_table.bxon", EffectName, Numbers);
        FindIn<SnowOthersEftNumTable>(*m_Pack, "others_effect_num_table.bxon", EffectName, Numbers);
    }

    return Numbers;
}
