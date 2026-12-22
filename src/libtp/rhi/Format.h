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

/** @brief A DXGI format's name without its prefix, for the formats textures use; null for any other. Ours. */
const char* GetDxgiFormatName(DXGI_FORMAT Value) noexcept;

} // namespace tp::rhi
