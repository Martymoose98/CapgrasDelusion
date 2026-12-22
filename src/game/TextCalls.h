#pragma once

#include <cstdint>
#include <string_view>

/**
 * @brief What a row of a text file does to the game when it is shown or over: <CB=function,...> calls a function of the map's script, which
 * gets FirstArgument and then what stands behind the name; <FLAG=B,number,TRUE> sets a flag of the story. 0x1400D8950 with 0x1400D7FB0,
 * 0x1400D8290 and 0x1400D8A60 (read). Up to 16 of them, with anything between.
 */
void RunTextCalls(std::string_view Calls, int32_t FirstArgument = -1);
