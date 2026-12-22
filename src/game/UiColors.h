#pragma once

#include <array>
#include <optional>

#include "libtp/res/ResourcePack.h"

/**
 * @brief The colours that the menus give to texts by name: grey for what cannot be chosen, red for a warning. In retail the PACK ui/system
 * brings the file along, and 0x140480280 (read) looks a name up in it.
 */
namespace ui_colors
{

static constexpr const char* kPackName = "param/xon/font_color_set";

static constexpr const char* kGreyOnPaper = "DISACTIVE_TEXT_COLOR_GRAY";
static constexpr const char* kGreyOnDark = "SYS_OPTION_INVALID_COLOR";

/** @brief A text's colour, ready for the linear picture: 0x140091250 (read) raises what is in the file to the power of 2.2. */
std::optional<std::array<float, 3>> Find(const tp::res::ResourcePack& Pack, const char* Name);

} // namespace ui_colors
