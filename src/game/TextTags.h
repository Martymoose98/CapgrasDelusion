#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

/**
 * @brief A text as it is shown: the player's name stands for <NIER>, and what else is in such brackets is no text. 0x1400DAF90 (read) and,
 * for the tags about letters, the tables at 0x1412EBE30 and 0x1412F3938. Not here yet: what the other tags do.
 */
std::string ExpandTextTags(std::string_view Text);

/**
 * @brief Puts into a text what its tags stand for, and leaves all other tags in it. <TEXT>, <ITEM>, <QUEST>, <NUM> and <DEC_1> take their
 * numbers from Parameters, one after the other in the order of the tags; <ITEM> takes two, the thing and how many. 0x1400DAB50 (read) with
 * the table at 0x1410F0E80. Not here: <INFO_TITLE>, <WORD_EDIT> and the three for keys.
 */
std::string ReplaceTextTags(std::string_view Text, std::span<const int32_t> Parameters);
