#pragma once

#include <cstdint>
#include <cstring>
#include <span>

/** @brief Takes values out of a bank's record one after the other. Past the end it gives zeros and remembers; retail does not check. */
class AkRecordReader
{
public:
    explicit AkRecordReader(std::span<const uint8_t> Bytes) noexcept : m_Bytes(Bytes) {}

    template <typename T>
    T Read(void) noexcept
    {
        T Value = {};

        if (Skip(sizeof(T)))
        {
            memcpy(&Value, m_Bytes.data() + m_Offset - sizeof(T), sizeof(T));
        }

        return Value;
    }

    bool Skip(uint64_t Size) noexcept
    {
        m_bIsDamaged = m_bIsDamaged || Size > m_Bytes.size() - m_Offset;
        m_Offset += m_bIsDamaged ? 0 : static_cast<size_t>(Size);

        return !m_bIsDamaged;
    }

    /** @brief A number in groups of seven bits, the highest first; a set top bit says that another follows. Inlined, as in 0x1409D6310. */
    uint32_t ReadVariable(void) noexcept
    {
        static constexpr uint32_t kGroupBits = 7;
        static constexpr uint8_t kGroupMask = 0x7F;

        uint8_t Group = Read<uint8_t>();
        uint32_t Value = Group & kGroupMask;

        while ((Group & ~kGroupMask) != 0 && !m_bIsDamaged)
        {
            Group = Read<uint8_t>();
            Value = Value << kGroupBits | (Group & kGroupMask);
        }

        return Value;
    }

    /** @brief Count itself, or 0 and damaged when that many elements cannot follow. */
    uint32_t CheckCount(uint32_t Count, size_t ElementSize) noexcept
    {
        m_bIsDamaged = m_bIsDamaged || uint64_t{ Count } * ElementSize > m_Bytes.size() - m_Offset;

        return m_bIsDamaged ? 0 : Count;
    }

    template <typename T>
    uint32_t ReadCount(size_t ElementSize) noexcept
    {
        return CheckCount(Read<T>(), ElementSize);
    }

    bool IsAtEnd(void) const noexcept { return !m_bIsDamaged && m_Offset == m_Bytes.size(); }
    bool IsFine(void) const noexcept { return !m_bIsDamaged; }

private:
    std::span<const uint8_t> m_Bytes;
    size_t m_Offset = 0;
    bool m_bIsDamaged = false;
};
