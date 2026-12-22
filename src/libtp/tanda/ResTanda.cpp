#include "libtp/tanda/ResTanda.h"

#include "capgras/Log.h"

namespace tp::tanda
{

void ResTanda::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    if (xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpTandaParam)))
    {
        m_pParam = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpTandaParam>();
    }

    if (m_pParam == nullptr || !IsIntact(*m_pParam, Bytes))
    {
        capgras::Log("%s: damaged", GetName());
        m_pParam = nullptr;
    }
}

template <typename T>
static const T* FindByName(const Table<T>& Entries, uint32_t NameHash) noexcept
{
    for (const T& Entry : Entries.Get())
    {
        if (Entry.m_Name.m_Hash == NameHash)
        {
            return &Entry;
        }
    }

    return nullptr;
}

const Composition* ResTanda::FindComposition(uint32_t NameHash) const noexcept
{
    return m_pParam != nullptr ? FindByName(m_pParam->m_Compositions, NameHash) : nullptr;
}

const Sprite* ResTanda::FindSprite(uint32_t NameHash) const noexcept
{
    return m_pParam != nullptr ? FindByName(m_pParam->m_Sprites, NameHash) : nullptr;
}

} // namespace tp::tanda
