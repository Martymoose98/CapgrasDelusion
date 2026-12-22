#include "game/TextLanguage.h"

#include <Windows.h>

/** @brief 0x1407C2190 numbers the Windows languages, 0x1403B1AB0 turns those numbers into the game's (read). */
TextLanguage GetUserTextLanguage(void) noexcept
{
    const LANGID User = LANGIDFROMLCID(GetUserDefaultLCID());
    const bool IsTraditional = SUBLANGID(User) == SUBLANG_CHINESE_TRADITIONAL || SUBLANGID(User) == SUBLANG_CHINESE_HONGKONG;

    switch (PRIMARYLANGID(User))
    {
    case LANG_JAPANESE:
        return TextLanguage::Japanese;
    case LANG_FRENCH:
        return TextLanguage::French;
    case LANG_GERMAN:
        return TextLanguage::German;
    case LANG_ITALIAN:
        return TextLanguage::Italian;
    case LANG_SPANISH:
        return TextLanguage::Spanish;
    case LANG_CHINESE:
        return IsTraditional ? TextLanguage::TraditionalChinese : TextLanguage::SimplifiedChinese;
    case LANG_KOREAN:
        return TextLanguage::Korean;
    default:
        return TextLanguage::English;
    }
}

const char* GetTextFileLanguage(TextLanguage Language) noexcept
{
    switch (Language)
    {
    case TextLanguage::Japanese:
        return "ja";
    case TextLanguage::French:
        return "fr";
    case TextLanguage::German:
        return "de";
    case TextLanguage::Italian:
        return "it";
    case TextLanguage::Spanish:
        return "es";
    case TextLanguage::SimplifiedChinese:
        return "cs";
    case TextLanguage::TraditionalChinese:
        return "ct";
    case TextLanguage::Korean:
        return "kr";
    default:
        return "en";
    }
}

const char* GetFontPackName(TextLanguage Language) noexcept
{
    switch (Language)
    {
    case TextLanguage::Japanese:
        return "ui/lang/lang_jp";
    case TextLanguage::SimplifiedChinese:
        return "ui/lang/lang_cn_s";
    case TextLanguage::TraditionalChinese:
        return "ui/lang/lang_cn_o";
    case TextLanguage::Korean:
        return "ui/lang/lang_kr";
    default:
        return "ui/lang/lang_en";
    }
}
