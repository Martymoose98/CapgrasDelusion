#include "game/QuestTable.h"

#include <algorithm>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"

/** @brief The head of the file, as far as it is needed. */
struct QuestFileHeader
{
    static constexpr uint32_t kMagic = 0x545351; // "QST"; the fourth byte tells in retail that the addresses are worked out
    static constexpr uint32_t kMagicMask = 0xFFFFFF;
    static constexpr int32_t kVersion = 20091006;

    uint32_t m_Magic;
    int32_t m_Version;
    uint32_t m_RecordsOffset;
    uint32_t m_Count;
};

static_assert(sizeof(QuestFileHeader) == 16);

QuestTable& QuestTable::GetInstance(void)
{
    static QuestTable s_Instance;

    return s_Instance;
}

bool QuestTable::Load(const tp::res::ResourcePack& Pack)
{
    static constexpr const char* kFileName = "nier_quest.qstl";

    Clear();
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(kFileName));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in its PACK", kFileName);
        return false;
    }

    const std::span<const uint8_t> Bytes = pFile->GetHeader();
    const auto* const pHeader = reinterpret_cast<const QuestFileHeader*>(Bytes.data());

    if (Bytes.size() < sizeof(QuestFileHeader) || (pHeader->m_Magic & QuestFileHeader::kMagicMask) != QuestFileHeader::kMagic ||
        pHeader->m_Version != QuestFileHeader::kVersion)
    {
        capgras::Log("%s is of another kind or version", kFileName);
        return false;
    }

    const size_t Offset = std::min<size_t>(pHeader->m_RecordsOffset, Bytes.size());
    const auto* const pRecords = reinterpret_cast<const QuestRecord*>(Bytes.data() + Offset);

    if (!capgras::ByteRange(Bytes.data(), Bytes.size()).ContainsArray(pRecords, pHeader->m_Count))
    {
        capgras::Log("%s is cut off", kFileName);
        return false;
    }

    m_Records = { pRecords, pHeader->m_Count };

    return true;
}

const QuestRecord* QuestTable::Find(int32_t Number) const noexcept
{
    static constexpr int32_t kNone = -1;
    static constexpr int32_t kFewestParts = 2;

    if (Number < 0 || static_cast<size_t>(Number) >= m_Records.size())
    {
        return nullptr;
    }

    const QuestRecord& Record = m_Records[static_cast<size_t>(Number)];

    return Record.m_Number != kNone && Record.m_PartCount_maybe >= kFewestParts ? &Record : nullptr;
}
