#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include "game/TitleMenu.h"

/**
 * @brief The start of the save file: the settings, and what the game keeps across its save files. Retail works with a copy at 0x1411FDF80.
 * Only the fields that the title reads are named; docs/formats/save_data.md lists more.
 */
struct SystemSaveData
{
    static constexpr uint32_t kVersion = 110; // 0x1403B3C30

    uint32_t m_Version;          // +0x00
    uint32_t m_Endings;          // +0x04, EndingFlag
    char m_ForbiddenName[0x20];  // +0x08: a new game may not take it; the one that was given up for ending D (inferred)
    uint32_t m_Difficulty;       // +0x28
    uint8_t m_Unread2C[4];
    uint32_t m_Clothes[3];       // +0x30: of the player before and after the years between, and of Kaine
    uint8_t m_Unread3C[0x30];
    uint8_t m_SlotBits;          // +0x6C, one for every save file that is there
    uint8_t m_Unread6D[3];
    uint32_t m_LastSaveLanguage; // +0x70, TextLanguage of the last save; 0 before the first
    uint32_t m_TextLanguage;     // +0x74, TextLanguage
    uint32_t m_VoiceLanguage;    // +0x78
    uint8_t m_Unread7C[0x12];
    uint8_t m_DecidesWithA;      // +0x8E, 0 when A and B are exchanged
    uint8_t m_Unread8F[0x6A];
    uint8_t m_HasDynamicResolution; // +0xF9
    uint8_t m_UnreadFA[0x12];
    int32_t m_MusicVolume;       // +0x10C, 0 to 10, as the other three
    int32_t m_EffectVolume;      // +0x110
    int32_t m_SystemVolume;      // +0x114
    int32_t m_VoiceVolume;       // +0x118
    uint8_t m_Unread11C[5];
    uint8_t m_HasTitleMusic;     // +0x121, the setting for the title's music after an ending
    uint8_t m_Unread122[3];
    uint8_t m_ActionButtons[15]; // +0x125, which button of the pad does what
    uint8_t m_ActionKeys[15];    // +0x134, KeyCode: the same for the keyboard
    uint8_t m_WalkKeys[4];       // +0x143, KeyCode: forward, back, left, right
    uint8_t m_OtherKeys[7];      // +0x147, KeyCode
    uint8_t m_Unread14E[0x8006];
    uint32_t m_Checksum;         // +0x8154, the sum of all bytes before it
};

static_assert(offsetof(SystemSaveData, m_SlotBits) == 0x6C && offsetof(SystemSaveData, m_TextLanguage) == 0x74);
static_assert(offsetof(SystemSaveData, m_DecidesWithA) == 0x8E && offsetof(SystemSaveData, m_HasTitleMusic) == 0x121);
static_assert(offsetof(SystemSaveData, m_HasDynamicResolution) == 0xF9);
static_assert(offsetof(SystemSaveData, m_WalkKeys) == 0x143 && offsetof(SystemSaveData, m_MusicVolume) == 0x10C);
static_assert(offsetof(SystemSaveData, m_ActionButtons) == 0x125 && offsetof(SystemSaveData, m_ActionKeys) == 0x134);
static_assert(offsetof(SystemSaveData, m_Checksum) == 0x8154 && sizeof(SystemSaveData) == 0x8158);

/**
 * @brief Reads the player's save file. Class name from RTTI. Ours only ever reads: it opens the file for reading, leaves it to others at
 * the same time, and has no code that writes one.
 */
class GameSaveDataManager
{
public:
    static constexpr int32_t kSlotCount = 7;

    /** @brief What came of loading. The numbers are retail's (0x14007BB40, read). */
    enum class LoadResult : uint8_t
    {
        Loaded = 0,
        NoFile = 8,
        Damaged = 17,
    };

    /** @brief 0x14007BB40 (read), without the file versions before the current one: those count as damaged here. */
    LoadResult Load(const std::filesystem::path& Path);

    /**
     * @brief The player's file, or an empty path: My Games\NieR Replicant ver.1.22474487139\Steam\<player>\GAMEDATA in the documents.
     * Retail asks Steam who the player is (0x14007B740, read); without Steam ours takes the file that was written last.
     */
    static std::filesystem::path FindPlayersFile(void);

    /** @brief Null when nothing is loaded. */
    const SystemSaveData* GetSystemData(void) const noexcept;

    /** @brief Whether the system data says that there is a save file in this place, 0 to 6. 0x1403BE800 (read). */
    bool HasSlot(int32_t Slot) const noexcept;

    /** @brief Whether that save file is whole. 0x1403BD7B0 (read). */
    bool IsSlotValid(int32_t Slot) const noexcept;

    /** @brief What the title has to know; a new player's when nothing is loaded. */
    TitleSaveInfo GetTitleInfo(void) const noexcept;

private:
    std::vector<uint8_t> m_File; // empty, or a whole file that has been checked
};
