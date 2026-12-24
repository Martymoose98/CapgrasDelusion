#pragma once

#include <cstdint>
#include <span>

#include "game/GameSaveDataManager.h"
#include "game/OptionList.h"

/** @brief How a setting is shown and changed. */
enum class OptionForm : uint8_t
{
    Text,     // one of a few values, each with a text
    Language, // the same with a picture of the language's name
    Bar,      // so many of ten steps
};

/** @brief One of the values that a setting can have. */
struct OptionValue
{
    int32_t m_Value;
    int32_t m_Text; // in nier_text.txd; for OptionForm::Language the number of the picture
};

/**
 * @brief A setting of the player: its row in the menu and its place in the save file. Retail has a branch for each in 0x1404914D0 (change),
 * 0x140496170 (show), 0x140492040 (compare) and 0x140495180 (take over), all read, and counts rows; the lists differ, so ours goes by the
 * name's text, which is the same in all of them.
 */
struct OptionField
{
    int32_t m_NameText;
    OptionPage m_Page;
    OptionForm m_Form;
    uint16_t m_Place; // in SystemSaveData
    uint8_t m_Size;   // in bytes, 1 or 4
    int32_t m_Least;  // of a bar; the most is always 10
    std::span<const OptionValue> m_Values;
};

/** @brief The texts of rows that are more than a value. */
enum OptionText : int32_t
{
    OptionText_HidesHud = 30056800,
    OptionText_AutoBattle = 30072900,
    OptionText_AutoMagic = 30073200,
    OptionText_Voice = 30052800,
    OptionText_Text = 30052900,
    OptionText_InactiveSound = 30070500,
    OptionText_OtherMusic = 30070600,
    OptionText_Preset = 30063700,
    OptionText_Brightness = 30063400,
    OptionText_Resolution = 30063500,
    OptionText_CameraStick = 1505000,
    OptionText_Orbs = 1501700,
    OptionText_Apply = 30050900,
    OptionText_Defaults = 30051000,

    // Ours, and not in the game's texts: GetOwnOptionText.
    OptionText_FriendlyFire = 2000000000,
    OptionText_PlayKaine = 2000000002,
};

/** @brief What stands for on in the place of our own setting: a number that nobody else would leave there. */
static constexpr int32_t OptionValue_StrikesAll = 0x5A;

/** @brief The same for a size of the window that was chosen here, and does not come from the game's own file. */
static constexpr uint8_t OptionValue_OwnWindow = 0x5B;

/** @brief The text of a row that the game does not have, in English; null for all others. */
const char* GetOwnOptionText(int32_t Number) noexcept;

/** @brief Null for a row that is no setting. */
const OptionField* FindOptionField(int32_t NameText) noexcept;
std::span<const OptionField> GetOptionFields(void) noexcept;

int32_t GetOption(const SystemSaveData& Settings, const OptionField& Field) noexcept;

/** @brief The value's place among those of the field; -1 for one that is not there. */
int32_t FindOptionValue(const SystemSaveData& Settings, const OptionField& Field) noexcept;

/**
 * @brief Whether an arrow would do anything. 0x1404944A0 and 0x1404941E0 (read).
 * @param IsLeft the arrow to less
 * @param IsFromHome in the game some cannot be changed
 */
bool CanChangeOption(const SystemSaveData& Settings, const OptionField& Field, bool IsLeft, bool IsFromHome) noexcept;

/** @brief One step to a side; values go round, bars do not. 0x1404914D0 (read). */
void ChangeOption(SystemSaveData& Settings, const OptionField& Field, bool IsLeft) noexcept;

/** @brief Whether a page has other values in one than in the other. 0x140492040 (read). */
bool IsOptionPageChanged(OptionPage Page, const SystemSaveData& Left, const SystemSaveData& Right) noexcept;

/** @brief Takes over what a page has. The part of 0x140495180 (read) that copies. */
void CopyOptionPage(OptionPage Page, const SystemSaveData& From, SystemSaveData& To) noexcept;

/** @brief The values of a new player. 0x140493F60 (read). @param NewPlayer those, as SystemSaveData::Reset makes them */
void ResetOptionPage(OptionPage Page, const SystemSaveData& NewPlayer, SystemSaveData& Settings, bool IsFromHome) noexcept;
