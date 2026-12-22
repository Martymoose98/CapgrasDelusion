#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "libtp/tanda/ResFontSdf.h"
#include "libtp/tanda/TandaParam.h"

namespace tp::tanda
{

/** @brief A character in its place: the rectangle of its picture, in the coordinates of the text's layer. */
struct Letter
{
    const FontGlyph* m_pGlyph;
    float m_Left;
    float m_Top;
    float m_Right;
    float m_Bottom;
};

/**
 * @brief The next character of a UTF-8 text, which is taken off it. 0x1407B5F00 (read). Ours gives 0xFFFD for bytes that are none, where
 * retail makes up a number.
 */
uint32_t TakeCharacter(std::string_view& Text) noexcept;

/**
 * @brief Puts a text's letters in their places: 0x14005CEE0, 0x14005BD90 and the start of 0x1400669C0 (read). Characters that the font
 * does not have are left out. Not here yet: breaking lines at the box's edge, justified text, and the codes 1 to 9 inside a text.
 */
std::vector<Letter> LayOutText(std::string_view Text, const TextSource& Style, const ResFontSdf& Font);

} // namespace tp::tanda
