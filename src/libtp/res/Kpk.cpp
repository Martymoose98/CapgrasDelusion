#include "libtp/res/Kpk.h"

#include <cstdlib>
#include <cstring>

namespace tp::res
{

static constexpr uint64_t kWideOffsetsStart = 16; // 0x140403A50
static constexpr uint64_t kLengthSize = sizeof(uint32_t);

static bool IsWide(const KpkHeader& Header) noexcept
{
    return Header.m_Width == KpkHeader::kWide;
}

bool Kpk::IsKpk(std::span<const uint8_t> File) noexcept
{
    if (File.size() < sizeof(KpkHeader))
    {
        return false;
    }

    const KpkHeader& Header = *reinterpret_cast<const KpkHeader*>(File.data());

    return Header.m_Magic[0] == 'K' && Header.m_Magic[1] == 'P' && (Header.m_Width == KpkHeader::kNarrow || IsWide(Header));
}

Kpk::Kpk(std::span<const uint8_t> File) noexcept : m_File(File)
{
    if (!IsKpk(File))
    {
        return;
    }

    const auto* Header = reinterpret_cast<const KpkHeader*>(File.data());
    const uint64_t OffsetsStart = IsWide(*Header) ? kWideOffsetsStart : sizeof(KpkHeader);
    const uint64_t OffsetSize = IsWide(*Header) ? sizeof(uint64_t) : sizeof(uint32_t);
    const uint64_t SizesStart = OffsetsStart + OffsetSize * Header->m_Count;
    const uint64_t NamesStart = SizesStart + sizeof(uint32_t) * uint64_t{ Header->m_Count };

    if (NamesStart > File.size())
    {
        return;
    }

    m_pHeader = Header;
    m_pOffsets = File.data() + OffsetsStart;
    m_pSizes = reinterpret_cast<const uint32_t*>(File.data() + SizesStart);

    if (!FindSizeOrder())
    {
        m_pHeader = nullptr;
        return;
    }

    FindNames(NamesStart);
}

uint64_t Kpk::GetOffset(uint32_t Index) const noexcept
{
    if (IsWide(*m_pHeader))
    {
        uint64_t Offset;
        memcpy(&Offset, m_pOffsets + sizeof(uint64_t) * Index, sizeof(Offset));

        return Offset;
    }

    return reinterpret_cast<const uint32_t*>(m_pOffsets)[Index];
}

/** @brief Whether every part ends in front of the next one, and the last one in the file. */
bool Kpk::FitsSizes(bool Swapped) const noexcept
{
    uint64_t End = 0;

    for (uint32_t Index = 0; Index < m_pHeader->m_Count; ++Index)
    {
        const uint64_t Start = GetOffset(Index);

        if (Start == 0)
        {
            continue;
        }

        // The parts of every shipped file lie in their order.
        if (Start < End || Start > m_File.size())
        {
            return false;
        }

        End = Start + (Swapped ? _byteswap_ulong(m_pSizes[Index]) : m_pSizes[Index]);
    }

    return End <= m_File.size();
}

bool Kpk::FindSizeOrder(void) noexcept
{
    m_bSwappedSizes = !FitsSizes(false);

    return !m_bSwappedSizes || FitsSizes(true);
}

/** @brief The names, if the file has them: they lie in front of the first part. */
void Kpk::FindNames(uint64_t NamesOffset) noexcept
{
    uint64_t FirstPart = m_File.size();

    for (uint32_t Index = m_pHeader->m_Count; Index > 0; --Index)
    {
        FirstPart = GetOffset(Index - 1) != 0 ? GetOffset(Index - 1) : FirstPart;
    }

    if (NamesOffset + kLengthSize > FirstPart)
    {
        return;
    }

    // A .pakl has the length, too, in the byte order of the consoles. Retail takes the parts of those by number.
    const uint32_t Stored = *reinterpret_cast<const uint32_t*>(m_File.data() + NamesOffset);
    const uint64_t Room = FirstPart - NamesOffset - kLengthSize;

    for (const uint32_t Length : { Stored, static_cast<uint32_t>(_byteswap_ulong(Stored)) })
    {
        if (Length > 0 && uint64_t{ Length } * m_pHeader->m_Count <= Room)
        {
            m_pNames = reinterpret_cast<const char*>(m_File.data() + NamesOffset + kLengthSize);
            m_NameLength = Length;

            return;
        }
    }
}

const uint8_t* Kpk::GetPart(int32_t Index) const noexcept
{
    if (Index < 0 || Index >= GetCount() || GetOffset(static_cast<uint32_t>(Index)) == 0)
    {
        return nullptr;
    }

    return m_File.data() + GetOffset(static_cast<uint32_t>(Index));
}

uint32_t Kpk::GetSize(int32_t Index) const noexcept
{
    if (Index < 0 || Index >= GetCount())
    {
        return 0;
    }

    return m_bSwappedSizes ? _byteswap_ulong(m_pSizes[Index]) : m_pSizes[Index];
}

std::span<const uint8_t> Kpk::GetBytes(int32_t Index) const noexcept
{
    const uint8_t* Part = GetPart(Index);

    return Part != nullptr ? std::span<const uint8_t>(Part, GetSize(Index)) : std::span<const uint8_t>();
}

const char* Kpk::GetName(int32_t Index) const noexcept
{
    if (m_pNames == nullptr || Index < 0 || Index >= GetCount())
    {
        return nullptr;
    }

    const char* Name = m_pNames + size_t{ m_NameLength } * static_cast<size_t>(Index);

    return memchr(Name, '\0', m_NameLength) != nullptr ? Name : nullptr;
}

int32_t Kpk::Find(const char* Name) const noexcept
{
    for (int32_t Index = 0; Index < GetCount(); ++Index)
    {
        const char* PartName = GetName(Index);

        if (Name != nullptr && PartName != nullptr && _stricmp(PartName, Name) == 0)
        {
            return Index;
        }
    }

    return kNotFound;
}

} // namespace tp::res
