#include "game/EffectOtherNames.h"

#include <algorithm>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/xon/ResXon.h"

void EffectOtherNames::Load(void)
{
    if (!m_Pack)
    {
        m_Pack = tp::fwk::ResourceManager::GetInstance().Load("param/effect/effect_another_name");
    }
}

void EffectOtherNames::Choose(const char* Table)
{
    const std::string FileName = std::string(Table) + ".bxon";

    if (m_Pack && m_Pack->IsReady() && m_Pack->Find(tp::fnd::HashTextPtr(FileName.c_str())) != nullptr)
    {
        m_Table = FileName;
    }
    else
    {
        capgras::Log("there is no table %s with other names of effects", FileName.c_str());
    }
}

const char* EffectOtherNames::Find(const char* EffectName) const
{
    if (!m_bIsInUse || m_Table.empty() || !m_Pack || !m_Pack->IsReady())
    {
        return EffectName;
    }

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(m_Pack->Find(tp::fnd::HashTextPtr(m_Table.c_str())));
    const auto* const pPackage = pFile != nullptr ? pFile->GetPayload<EffectAnotherNamePackage>() : nullptr;

    if (pPackage == nullptr)
    {
        return EffectName;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (!Bytes.ContainsArray(pPackage->m_Rows.Get(), pPackage->m_Count))
    {
        return EffectName;
    }

    const std::span<const EffectAnotherNamePackage::Row> Rows(pPackage->m_Rows.Get(), pPackage->m_Count);
    const uint32_t Hash = tp::fnd::HashTextPtr(EffectName).GetHash();
    const auto Found = std::ranges::find_if(Rows, [Hash](const auto& Row) { return Row.m_Name.m_Hash == Hash; });
    const char* const pOther = Found != Rows.end() ? Found->m_OtherName.Get() : nullptr;

    return pOther != nullptr && Bytes.ContainsText(pOther) ? pOther : EffectName;
}
