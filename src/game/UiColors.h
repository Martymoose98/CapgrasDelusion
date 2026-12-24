#pragma once

#include <array>
#include <optional>

#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The colours that the menus give to texts by name: grey for what cannot be chosen, red for a warning. In retail the PACK ui/system
 * brings the file along, and 0x140480280 (read) looks a name up in it.
 */
namespace ui_colors
{

static constexpr const char* kPackName = "param/xon/font_color_set";

static constexpr const char* kGreyOnPaper = "DISACTIVE_TEXT_COLOR_GRAY";
static constexpr const char* kGreyOnDark = "SYS_OPTION_INVALID_COLOR";
static constexpr const char* kLowerValue = "STATUS_DOWN_COLOR"; // the one of two weapons that is worse there
static constexpr const char* kQuestStep = "QUEST_EXPLAIN_COLOR";

/** @brief The colours of a text and of its shadow, ready for the linear picture. */
struct TextColor
{
    std::array<float, 3> m_Letters;
    std::array<float, 3> m_Shadow;
};

/** @brief 0x140091250 and 0x140091130 (read) raise what is in the file to the power of 2.2. */
std::optional<TextColor> Find(const tp::res::ResourcePack& Pack, const char* Name);

/** @brief Gives a text one of them, or its own again. */
void Set(const tp::tanda::CompositionNode& Owner, const char* Layer, const std::optional<TextColor>& Color);

} // namespace ui_colors
