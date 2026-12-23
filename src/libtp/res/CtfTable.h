#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace tp::res
{

/**
 * @brief The start of a CTF, a table of the older engine: records of one size behind each other. Which kind of records they are the file
 * does not say; a version that is not the expected one is refused. The names are ours. Read in 0x140404860, 0x140404920 and 0x140843AC0.
 */
struct CtfHeader
{
    static constexpr char kMagic[3] = { 'C', 'T', 'F' };

    char m_Magic[3];
    char m_Kind; // 0 or 'g' for the cameras of a map, 'i' for a .pbs
    uint32_t m_Version;
    uint32_t m_Count;
    uint32_t m_Unknown0C; // 0, 4 or 16, not looked at
};

static_assert(sizeof(CtfHeader) == 16);

/** @brief The records behind a header of a version, whatever its kind, or none when it is another one or the file is too short. Ours. */
template <typename Record>
std::span<const Record> GetCtfRecords(std::span<const uint8_t> File, uint32_t Version) noexcept
{
    const auto* Header = reinterpret_cast<const CtfHeader*>(File.data());

    if (File.size() < sizeof(CtfHeader) || Header->m_Magic[0] != CtfHeader::kMagic[0] || Header->m_Magic[1] != CtfHeader::kMagic[1] ||
        Header->m_Magic[2] != CtfHeader::kMagic[2] || Header->m_Version != Version ||
        (File.size() - sizeof(CtfHeader)) / sizeof(Record) < Header->m_Count)
    {
        return {};
    }

    return { reinterpret_cast<const Record*>(File.data() + sizeof(CtfHeader)), Header->m_Count };
}

/** @brief The same, and the kind has to be right, too. */
template <typename Record>
std::span<const Record> GetCtfRecords(std::span<const uint8_t> File, char Kind, uint32_t Version) noexcept
{
    const std::span<const Record> Records = GetCtfRecords<Record>(File, Version);
    const bool IsOfKind = !Records.empty() && reinterpret_cast<const CtfHeader*>(File.data())->m_Kind == Kind;

    return IsOfKind ? Records : std::span<const Record>();
}

} // namespace tp::res
