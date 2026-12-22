#pragma once

#include <string>
#include <string_view>

/**
 * @brief A text as it is shown: the player's name stands for <NIER>, and what else is in such brackets is no text. 0x1400DAF90 (read) and,
 * for the tags about letters, the tables at 0x1412EBE30 and 0x1412F3938. Not here yet: what the other tags do.
 */
std::string ExpandTextTags(std::string_view Text);
