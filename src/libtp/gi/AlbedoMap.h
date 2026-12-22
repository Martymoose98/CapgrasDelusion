#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/GeoGuid.h"

namespace tp::gi
{

/** @brief A GUID as libtp's own tools write one: each half with its upper 32 bits first. 0x14071A8A0 and 0x14071ABB0 (read). */
struct SwappedGuid
{
    uint32_t m_Words[4];

    Geo::GeoGuid Get(void) const noexcept
    {
        static constexpr uint32_t kBitsPerWord = 32;

        return { uint64_t{ m_Words[0] } << kBitsPerWord | m_Words[1], uint64_t{ m_Words[2] } << kBitsPerWord | m_Words[3] };
    }
};

/**
 * @brief An .albedo file (class tp::gi::ResEnlightenAlbedo, vtable 0x140CC2E00): the colours of a system's surfaces, baked, one for each
 * pixel of its lightmap. Every system with a lightmap has one (measured, 154). Without it a system stays grey until the renderer has
 * drawn its colours. The names are ours; the fields up to the offset are read from 0x14071A8A0, the size is measured.
 */
struct AlbedoMap
{
    static constexpr uint32_t kMagic = 0x44424C41; // "ALBD"
    static constexpr uint32_t kVersion = 1;        // in all files; retail does not compare it
    static constexpr size_t kBytesPerPixel = 4;    // red, green, blue; the fourth is 255 in all files

    uint32_t m_Magic;
    uint32_t m_Version;
    uint32_t m_LevelHash; // of the lighting PACK's name; 0 follows
    uint32_t m_Unknown0C;
    SwappedGuid m_SystemId;
    uint16_t m_Width;
    uint16_t m_Height;
    uint16_t m_RowPitch; // a multiple of 256
    uint16_t m_Unknown26;
    uint32_t m_PixelOffset;
    uint32_t m_PixelSize;

    std::span<const uint8_t> GetRow(uint32_t Row) const noexcept
    {
        return { reinterpret_cast<const uint8_t*>(this) + m_PixelOffset + size_t{ m_RowPitch } * Row, m_Width * kBytesPerPixel };
    }

    /** @brief The map at the start of File, or null when it is not one or not whole. Ours: retail compares the magic only. */
    static const AlbedoMap* Open(std::span<const uint8_t> File) noexcept;
};

static_assert(sizeof(AlbedoMap) == 48);

} // namespace tp::gi
