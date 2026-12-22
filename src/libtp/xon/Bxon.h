#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"

namespace tp::xon
{

/**
 * @brief A name inside a file: its FNV-1 hash and a pointer to it. The name is retail's (RTTI); that it is this pair of fields is
 * inferred from the name and from the records in the files.
 */
struct hash_utf8_ptr
{
    uint32_t m_Hash;
    fnd::RelPtr<char> m_Text;

    fnd::HashTextPtr Get(void) const noexcept { return fnd::HashTextPtr(m_Hash, m_Text.Get()); }
};

static constexpr char kBxonMagic[4] = { 'B', 'X', 'O', 'N' };
static constexpr uint32_t kBxonVersion = 3;

/**
 * @brief The header every BXON document starts with. The name is ours.
 */
struct BxonHeader
{
    char m_Magic[4];
    uint32_t m_Version;
    uint32_t m_TypeId;
    fnd::RelPtr<char> m_TypeName;
    fnd::RelPtr<uint8_t> m_Payload;

    /**
     * @brief The check in front of every payload: version 3, then the type's id. Retail has it once per type: 0x14086F4C0 for
     * tpArchiveFileParam, 0x14086F4A0 for directory.arc, 0x140892D20 for tpGxTexHead (read).
     */
    bool Is(uint32_t TypeId) const noexcept { return m_Version == kBxonVersion && m_TypeId == TypeId; }

    /**
     * @brief The payload as a T, or null when the document is of another type. Read in 0x1408ED1F0, which has it inlined.
     */
    template <typename T>
    const T* GetPayload(void) const noexcept
    {
        return Is(T::kTypeId) ? reinterpret_cast<const T*>(m_Payload.Get()) : nullptr;
    }
};

static_assert(sizeof(BxonHeader) == 20);

/**
 * @brief Whether Document is a BXON whose header, type name and PayloadSize payload bytes lie inside Bytes. Ours: retail compares
 * neither the magic nor the pointers.
 */
inline bool IsBxon(const capgras::ByteRange& Bytes, const void* Document, size_t PayloadSize) noexcept
{
    if (!Bytes.Contains(Document, sizeof(BxonHeader)))
    {
        return false;
    }

    const BxonHeader& Header = *static_cast<const BxonHeader*>(Document);

    return memcmp(Header.m_Magic, kBxonMagic, sizeof(kBxonMagic)) == 0 && Bytes.ContainsText(Header.m_TypeName.Get()) &&
           Bytes.Contains(Header.m_Payload.Get(), PayloadSize);
}

} // namespace tp::xon
