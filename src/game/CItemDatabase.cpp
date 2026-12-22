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

CItemDatabase& CItemDatabase::GetInstance(void)
{
    static CItemDatabase s_Instance;

    return s_Instance;
}

bool CItemDatabase::Load(const tp::res::ResourcePack& Pack)
{
    static constexpr const char* kFileName = "nier_item.itdll";

    Clear();
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(kFileName));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in its PACK", kFileName);
        return false;
    }

    const std::span<const uint8_t> Bytes = pFile->GetHeader();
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
