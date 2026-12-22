#include "libtp/gi/AlbedoMap.h"

namespace tp::gi
{

const AlbedoMap* AlbedoMap::Open(std::span<const uint8_t> File) noexcept
{
    if (File.size() < sizeof(AlbedoMap))
    {
        return nullptr;
    }

    const auto* Map = reinterpret_cast<const AlbedoMap*>(File.data());
    const uint64_t PixelBytes = uint64_t{ Map->m_RowPitch } * Map->m_Height;

    if (Map->m_Magic != kMagic || Map->m_Version != kVersion || Map->m_RowPitch < Map->m_Width * kBytesPerPixel ||
        Map->m_PixelSize != PixelBytes || Map->m_PixelOffset + PixelBytes != File.size())
    {
        return nullptr;
    }

    return Map;
}

} // namespace tp::gi
