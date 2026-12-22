#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace capgras
{

/**
 * @brief The bytes a file was loaded into, for asking whether what its pointers name lies inside. Ours: retail follows every
 * pointer unchecked, so a damaged file crashes it.
 */
class ByteRange
{
public:
    ByteRange(const void* Begin, size_t Size) noexcept
        : m_Begin(reinterpret_cast<uintptr_t>(Begin)), m_End(reinterpret_cast<uintptr_t>(Begin) + Size)
    {
    }

    bool Contains(const void* Address, uint64_t Size) const noexcept
    {
        const uintptr_t Start = reinterpret_cast<uintptr_t>(Address);

        return Start >= m_Begin && Start <= m_End && Size <= m_End - Start;
    }

    /** @brief A table of Count records; an empty one may have a null address. */
    template <typename T>
    bool ContainsArray(const T* First, uint32_t Count) const noexcept
    {
        return Count == 0 || Contains(First, uint64_t{ sizeof(T) } * Count);
    }

    /** @brief A text that starts inside and whose NUL is inside too. */
    bool ContainsText(const char* Text) const noexcept
    {
        return Contains(Text, 1) && memchr(Text, '\0', m_End - reinterpret_cast<uintptr_t>(Text)) != nullptr;
    }

private:
    uintptr_t m_Begin;
    uintptr_t m_End;
};

} // namespace capgras
