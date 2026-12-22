#pragma once

#include <cstdint>
#include <span>

#include "capgras/ByteRange.h"

namespace tp::res
{

/**
 * @brief The start of a KPK, the package of Cavia's older engine: a file made of numbered parts (docs/formats/kpk.md). Behind it come the
 * places of the parts, counted from the start of the file, their sizes, then the length of a name and the names. The names here are ours:
 * the format has no type information.
 */
struct KpkHeader
{
    static constexpr char kNarrow = 'K'; // places of 32 bits, right behind this header
    static constexpr char kWide = '2';   // places of 64 bits, at +0x10; no shipped file is one

    char m_Magic[2]; // "KP"
    char m_Width;
    uint8_t m_Kind; // 'y' for models, collision and scripts, 0x7F for motions and effects
    uint32_t m_Count;
    uint32_t m_Version_maybe; // 0, and 137 in every .efd
};

static_assert(sizeof(KpkHeader) == 12);

/**
 * @brief A KPK inside bytes that belong to somebody else. Retail has no class for it and does the same few steps wherever it needs a part;
 * it trusts the file, ours checks it once.
 */
class Kpk
{
public:
    static constexpr int32_t kNotFound = -1;

    Kpk(void) = default;

    /** @brief A file that is no KPK, or whose tables or parts reach past its end, has no parts. */
    explicit Kpk(std::span<const uint8_t> File) noexcept;

    /** @brief The test in front of every use: 'K', 'P', then 'K' or '2'. 0x1403F8BE0 (read). */
    static bool IsKpk(std::span<const uint8_t> File) noexcept;

    bool IsValid(void) const noexcept { return m_pHeader != nullptr; }
    uint8_t GetKind(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_Kind : 0; }
    int32_t GetCount(void) const noexcept { return m_pHeader != nullptr ? static_cast<int32_t>(m_pHeader->m_Count) : 0; }

    /** @brief The start of a part, or null for one that is empty or not there. 0x140403A50 (read). */
    const uint8_t* GetPart(int32_t Index) const noexcept;

    /**
     * @brief A part's size as the file gives it. 0x140419700 (read). In 47 of the shipped .mdvl files the sizes have the byte order of the
     * consoles; retail never looks at those, ours turns them round.
     */
    uint32_t GetSize(int32_t Index) const noexcept;

    /** @brief A part, or nothing. Ours. */
    std::span<const uint8_t> GetBytes(int32_t Index) const noexcept;

    /** @brief A part's name, or null in a package without names. Inlined in 0x140184E20 (read). */
    const char* GetName(int32_t Index) const noexcept;

    /** @brief The part called Name, whatever the case of its letters, or kNotFound. 0x140184E20 (read). */
    int32_t Find(const char* Name) const noexcept;

private:
    uint64_t GetOffset(uint32_t Index) const noexcept;
    bool FindSizeOrder(void) noexcept;
    bool FitsSizes(bool Swapped) const noexcept;
    void FindNames(uint64_t NamesOffset) noexcept;

    std::span<const uint8_t> m_File;
    const KpkHeader* m_pHeader = nullptr;
    const uint8_t* m_pOffsets = nullptr;
    const uint32_t* m_pSizes = nullptr;
    const char* m_pNames = nullptr;
    uint32_t m_NameLength = 0;
    bool m_bSwappedSizes = false;
};

} // namespace tp::res
