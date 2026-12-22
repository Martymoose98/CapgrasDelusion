#include "game/OptionList.h"

#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

const char* GetOptionListName(OptionPage Page, const OptionProgress& Progress) noexcept
{
    switch (Page)
    {
    case OptionPage::Settings:
        return "ui_option_setting_param_list.bxon";
    case OptionPage::Language:
        return "ui_option_language_list.bxon";
    case OptionPage::Game:
        return Progress.m_bHasWeaponKinds ? "ui_option_game_list.bxon" : "ui_option_game_first_part_list.bxon";
    case OptionPage::Camera:
        return "ui_option_camera_list.bxon";
    case OptionPage::Screen:
        return "ui_option_screen_list.bxon";
    case OptionPage::Sound:
        return Progress.m_bHasEnding ? "ui_option_sound_list.bxon" : "ui_option_sound_not_clear_list.bxon";
    case OptionPage::AutoBattle:
        return Progress.m_bHasWeaponKinds ? "ui_option_auto_battle_list.bxon" : "ui_option_auto_battle_first_part_list.bxon";
    case OptionPage::Controls:
        return "ui_option_key_config_list.bxon";
    case OptionPage::Others:
        return "ui_option_others_list.bxon";
    case OptionPage::Difficulty:
        return "ui_difficulty_list.bxon";
    case OptionPage::Clothes:
        return "ui_costume_character_list.bxon";
    case OptionPage::Credits:
        return "ui_credit_list.bxon";
    default:
        return "";
    }
}

const char* GetFirstOptionListName(const OptionProgress& Progress) noexcept
{
    if (Progress.m_bHasGreeting)
    {
        return Progress.m_bHasClothes ? "ui_setting_category_full_list.bxon" : "ui_setting_category_last_greeting_list.bxon";
    }

    if (Progress.m_bHasEnding)
    {
        return Progress.m_bHasClothes ? "ui_setting_category_costume_list.bxon" : "ui_setting_category_credit_list.bxon";
    }

    return Progress.m_bHasClothes ? "ui_setting_category_base_plus_dlc_list.bxon" : "ui_setting_category_base_list.bxon";
}

const OptionSettingItemListParam* FindOptionList(const tp::res::ResourcePack& Pack, const char* Name)
{
    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(Name)));

    return pFile != nullptr ? pFile->GetPayload<OptionSettingItemListParam>() : nullptr;
}
