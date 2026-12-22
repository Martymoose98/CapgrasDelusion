#pragma once

#include <cstdint>

#include <dxgiformat.h>

namespace tp::rhi
{

/**
 * @brief libtp's own pixel format number, 0 to 65. The values have no names yet: nothing here needs one by name.
 */
enum class Format : uint32_t
{
    Unknown = 0,
};

/** @brief The DXGI format of a libtp format. 0x14079E270 (read). Ours answers DXGI_FORMAT_UNKNOWN past the table's end. */
DXGI_FORMAT GetDxgiFormat(Format Value) noexcept;

/** @brief How a format stores its pixels: one by one, or in the 4 x 4 blocks of BC1 to BC7. Ours. */
struct FormatLayout
{
    uint32_t m_BlockSize = 1; // pixels along one side
    uint32_t m_BytesPerBlock = 0;
};

/** @brief The layout of the formats textures use; 0 bytes for any other. Ours. */
FormatLayout GetFormatLayout(DXGI_FORMAT Value) noexcept;

/** @brief Whether reading the format turns sRGB values into linear ones. Ours. */
bool IsSrgbFormat(DXGI_FORMAT Value) noexcept;

/** @brief The sRGB form of a format, which follows its plain form in libtp's list; the format itself when it has none. Ours. */
Format GetSrgbFormat(Format Value) noexcept;

/** @brief A DXGI format's name without its prefix, for the formats textures use; null for any other. Ours. */
const char* GetDxgiFormatName(DXGI_FORMAT Value) noexcept;

} // namespace tp::rhi
