#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/res/ResourcePack.h"

/** @brief The lists of the options' menu, each a page of it. The numbers are retail's (0x14048CB70, read). */
enum class OptionPage : int32_t
{
    Settings = 0, // the eight pages from here to Others
    Language = 1,
    Game = 2,
    Camera = 3,
    Screen = 4,
    Sound = 5,
    AutoBattle = 6,
    Controls = 7,
    Others = 8,
    Difficulty = 9,
    Clothes = 10,
    Credits = 11,
    Count = 12,
};

/** @brief A list of the options' menu, as its file has it. Type name and id are retail's. */
struct OptionSettingItemListParam
{
    static constexpr uint32_t kTypeId = 0xE185F7FD;
    static constexpr const char* kPackName = "ui/menu_param/ui_option_setting_param";

    enum class Kind : uint8_t
    {
        Space = 0, // an empty line, which nobody can choose
        Button = 1,
        Value = 2,
        Bar = 3,
    };

    struct Item
    {
        int32_t m_NameText; // in nier_text.txd, as the next one; -1 for none
        int32_t m_HelpText;
        tp::fnd::RelPtr<char> m_Comment;
        Kind m_Kind;
        uint8_t m_IsIndented; // it depends on the one above it
        uint8_t m_Unused[2];
        uint32_t m_ValueCount;
        tp::fnd::RelPtr<uint8_t> m_Values; // texts with comments; the menu's code has its own
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Item> m_Items;

    std::span<const Item> GetItems(void) const noexcept { return { m_Items.Get(), m_Count }; }
};

static_assert(sizeof(OptionSettingItemListParam::Item) == 24 && sizeof(OptionSettingItemListParam) == 8);

/** @brief What decides which of several lists a page has. */
struct OptionProgress
{
    bool m_bHasWeaponKinds = false; // the second and the third kind of weapon, after the years between (flags read, their meaning inferred)
    bool m_bHasEnding = false;      // any
    bool m_bHasClothes = false;     // other ones than the usual
    bool m_bHasGreeting = false;    // after the last ending (inferred)
};

/** @brief The file of a page. 0x14048CB70 (read). */
const char* GetOptionListName(OptionPage Page, const OptionProgress& Progress) noexcept;

/** @brief The list that the title has in front of them all. 0x140498A80 (read) knows its rows; that these files go with it is inferred. */
const char* GetFirstOptionListName(const OptionProgress& Progress) noexcept;

/** @brief Null when the PACK does not have it. */
const OptionSettingItemListParam* FindOptionList(const tp::res::ResourcePack& Pack, const char* Name);
