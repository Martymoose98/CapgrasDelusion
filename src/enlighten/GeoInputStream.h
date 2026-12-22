#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Geo
{

/**
 * @brief What the loaders of the lighting data read from. Class name from RTTI (vtable 0x140CC42F8, seven slots); the names of the slots
 * are ours but for what they do, which is read from GeoMemoryStream. Slot 2 (0x140769ED0), which reads a whole stream, is not built:
 * nothing calls it.
 */
class IGeoInputStream
{
public:
    virtual ~IGeoInputStream(void) = default;

    /** @brief Reads up to Count elements of Size bytes. @return how many whole elements there were. */
    virtual uint64_t Read(void* Target, uint64_t Size, uint64_t Count) = 0;

    virtual uint64_t GetPosition(void) const = 0;

    /** @return false, and stays where it is, when Position lies behind the end. */
    virtual bool SetPosition(uint64_t Position) = 0;

    virtual bool IsAtEnd(void) const = 0;

    /** @brief Whether every read so far was whole. */
    virtual bool IsOk(void) const = 0;

    /** @brief One value of a file, as its bytes lie there; 0 when the stream is too short. Ours. */
    template <typename T>
    T ReadValue(void)
    {
        T Value{};
        Read(&Value, sizeof(T), 1);

        return Value;
    }
};

/**
 * @brief A stream over bytes that somebody else keeps. Class name from RTTI (vtable 0x140CCD968). Retail's can also be written to; the
 * game only reads.
 *
 * DELIBERATE DEVIATION: retail's IsOk (0x14003EBA0, read) only says that the stream has bytes at all, so a file that is too short is
 * taken as it is. Ours remembers a short read, and a damaged file is refused.
 */
class GeoMemoryStream final : public IGeoInputStream
{
public:
    explicit GeoMemoryStream(std::span<const uint8_t> Bytes) noexcept : m_Bytes(Bytes) {}

    uint64_t Read(void* Target, uint64_t Size, uint64_t Count) override; // 0x14076B390 (read)
    uint64_t GetPosition(void) const override { return m_Position; }
    bool SetPosition(uint64_t Position) override;                              // 0x14076B980 (read)
    bool IsAtEnd(void) const override { return m_Position >= m_Bytes.size(); } // 0x14076B260 (read)
    bool IsOk(void) const override { return m_bOk; }

private:
    std::span<const uint8_t> m_Bytes;
    uint64_t m_Position = 0;
    bool m_bOk = true;
};

/** @brief How the bytes of a data block are aligned: the solvers load them 16 at a time. Retail's texts call it g_RequiredAlignment. */
inline constexpr size_t kDataBlockAlignment = 16;

/** @brief The next border of kDataBlockAlignment at or behind Position. */
constexpr uint64_t AlignToDataBlock(uint64_t Position) noexcept
{
    return (Position + kDataBlockAlignment - 1) / kDataBlockAlignment * kDataBlockAlignment;
}

/** @brief Bytes on a border of kDataBlockAlignment. Ours, in the place of retail's aligned allocations. */
class AlignedBytes
{
public:
    AlignedBytes(void) = default;
    explicit AlignedBytes(size_t Size) : m_Units((Size + kDataBlockAlignment - 1) / kDataBlockAlignment), m_Size(Size) {}

    uint8_t* data(void) noexcept { return reinterpret_cast<uint8_t*>(m_Units.data()); }
    const uint8_t* data(void) const noexcept { return reinterpret_cast<const uint8_t*>(m_Units.data()); }
    size_t size(void) const noexcept { return m_Size; }
    bool empty(void) const noexcept { return m_Size == 0; }
    std::span<const uint8_t> GetSpan(void) const noexcept { return { data(), m_Size }; }

private:
    struct alignas(kDataBlockAlignment) Unit
    {
        uint8_t m_Bytes[kDataBlockAlignment];
    };

    std::vector<Unit> m_Units;
    size_t m_Size = 0;
};

} // namespace Geo
