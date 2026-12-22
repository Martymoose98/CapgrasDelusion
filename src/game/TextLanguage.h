#pragma once

#include <cstdint>

/** @brief The game's text languages. The numbers are retail's (0x1403B1AB0, read). */
enum class TextLanguage : uint32_t
{
    Japanese = 1,
    English = 2,
    French = 3,
    German = 4,
    Italian = 5,
    Spanish = 6,
    SimplifiedChinese = 7,
    TraditionalChinese = 8,
    Korean = 9,
};

/** @brief The Windows user's language, English for one the game does not have. 0x1403B1AB0 (read). */
TextLanguage GetUserTextLanguage(void) noexcept;

/** @brief The short name of a language in the names of the text files: ja, en, fr, de, it, es, cs, ct, kr. */
const char* GetTextFileLanguage(TextLanguage Language) noexcept;

/** @brief The PACK that brings a language's font with it: the table at 0x140AC6180 (read). */
const char* GetFontPackName(TextLanguage Language) noexcept;
