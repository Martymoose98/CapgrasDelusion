#include "game/CItemDatabase.h"

#include <algorithm>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"

/** @brief The head of the file; the records follow it. */
struct ItemFileHeader
{
    static constexpr uint32_t kMagic = 0x445449; // "ITD"; the fourth byte tells in retail that the addresses are worked out
    static constexpr uint32_t kMagicMask = 0xFFFFFF;
    static constexpr int32_t kVersion = 20091028;

    uint32_t m_Magic;
    int32_t m_Version;
    uint32_t m_RecordsOffset;
    uint32_t m_Unknown_0C;
    uint32_t m_Count;
    uint32_t m_Unknown_14;
    uint64_t m_Address;
};

static_assert(sizeof(ItemFileHeader) == 32);

std::span<const ItemEffect> ItemRecord::GetEffects(void) const noexcept
{
    return { m_Effects, static_cast<size_t>(std::clamp<int32_t>(m_EffectCount, 0, kMaxEffects)) };
}

uint32_t ItemRecord::GetEffectKinds(void) const noexcept
{
    uint32_t Kinds = 0;

    for (const ItemEffect& Effect : GetEffects())
    {
        Kinds |= 1u << static_cast<uint32_t>(Effect.m_Kind);
    }

    return Kinds;
}

float ItemRecord::GetEffect(ItemEffect::Kind Which) const noexcept
{
    const std::span<const ItemEffect> Effects = GetEffects();
    const auto Found = std::ranges::find(Effects, Which, &ItemEffect::m_Kind);

    return Found != Effects.end() ? Found->m_Value : 0.0f;
}

int32_t ItemRecord::GetMostCount(void) const noexcept
{
    static constexpr int32_t kMostUsable = 10;
    static constexpr int32_t kMost = 99;

    return (m_Flags & Flag_Single) != 0 ? 1 : (m_Flags & Flag_Usable) != 0 ? kMostUsable : kMost;
}

static constexpr const char* kFileName = "nier_item.itdll";

CItemDatabase& CItemDatabase::GetInstance(void)
{
    static CItemDatabase s_Instance;

    return s_Instance;
}

bool CItemDatabase::Load(const tp::res::ResourcePack& Pack)
{
    Clear();
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(kFileName));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in its PACK", kFileName);
        return false;
    }

    return Load(pFile->GetHeader());
}

bool CItemDatabase::Load(std::span<const uint8_t> Bytes)
{
    Clear();
    const auto* const pHeader = reinterpret_cast<const ItemFileHeader*>(Bytes.data());

    if (Bytes.size() < sizeof(ItemFileHeader) || (pHeader->m_Magic & ItemFileHeader::kMagicMask) != ItemFileHeader::kMagic ||
        pHeader->m_Version != ItemFileHeader::kVersion)
    {
        capgras::Log("%s is of another kind or version", kFileName);
        return false;
    }

    const size_t Offset = std::min<size_t>(pHeader->m_RecordsOffset, Bytes.size());
    const auto* const pRecords = reinterpret_cast<const ItemRecord*>(Bytes.data() + Offset);

    if (!capgras::ByteRange(Bytes.data(), Bytes.size()).ContainsArray(pRecords, pHeader->m_Count))
    {
        capgras::Log("%s is cut off", kFileName);
        return false;
    }

    m_Records = { pRecords, pHeader->m_Count };

    return true;
}

const ItemRecord* CItemDatabase::Find(int32_t Number) const noexcept
{
    const auto IsIt = [Number](const ItemRecord& Record) { return Record.m_Number == Number; };
    const auto Found = std::find_if(m_Records.begin(), m_Records.end(), IsIt);

    return Found != m_Records.end() ? &*Found : nullptr;
}
