#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

#include "game/GameSaveData.h"
#include "game/TitleMenu.h"

/** @brief What SystemSaveData::m_AutoBattle has a switch for. The numbers are those of 0x1403B2EB0; the options' menu says what they are. */
enum AutoBattle : size_t
{
    AutoBattle_Attack = 0,
    AutoBattle_Magic = 1,
    AutoBattle_OtherMagic = 2, // always as the one before it
    AutoBattle_Guard = 3,
    AutoBattle_Items = 4,
    AutoBattle_WeaponSwitch = 5,
    AutoBattle_Count = 6,
};

/** @brief What the characters of the player can wear, by the numbers of the save. */
enum Clothes : uint32_t
{
    Clothes_Usual,
    Clothes_Kabuki,
    Clothes_Samurai,
    Clothes_Android,      // for each another one of them
    Clothes_OtherAndroid, // only for Kaine
    Clothes_Count,
};

/**
 * @brief The start of the save file: the settings, and what the game keeps across its save files. Retail works with a copy at 0x1411FDF80.
 * The settings are those of the options' menu (0x140496170, read), with 0 and 1 for off and on and 1 to 10 for the camera's bars.
 */
struct SystemSaveData
{
    static constexpr uint32_t kVersion = 110;     // 0x1403B3C30
    static constexpr uint32_t kLayoutVersion = 10;

    uint32_t m_Version;          // +0x00
    uint32_t m_Endings;          // +0x04, EndingFlag
    char m_ForbiddenName[0x20];  // +0x08: a new game may not take it
    uint32_t m_Difficulty;       // +0x28
    uint8_t m_Unread2C[4];
    uint32_t m_Clothes[3];       // +0x30, Clothes: two for the player, by which models he has, and one for Kaine
    uint32_t m_EmilsClothes;     // +0x3C
    uint8_t m_Unread40[0x10];
    uint8_t m_HasClothes[Clothes_Count]; // +0x50: which of them the player can choose (0x1403B3C60, read)
    uint8_t m_Unread55[0xF];
    uint8_t m_HasBlood;          // +0x64, of the player: no menu has it, but 0x1406C7B90 and nine more places ask for it
    uint8_t m_Unread65[3];
    uint32_t m_LayoutVersion;    // +0x68
    uint8_t m_SlotBits;          // +0x6C, one for every save file that is there
    uint8_t m_Unread6D[3];
    uint32_t m_LastSaveLanguage; // +0x70, TextLanguage of the last save; 0 before the first
    uint32_t m_TextLanguage;     // +0x74, TextLanguage
    uint32_t m_VoiceLanguage;    // +0x78
    uint8_t m_HasSubtitles;      // +0x7C
    uint8_t m_Unread7D[3];
    uint32_t m_KeyboardLayout;   // +0x80: QWERTY, AZERTY, QWERTZ
    uint8_t m_Vibrates;          // +0x84
    uint8_t m_ShowsPlayerGauges; // +0x85
    uint8_t m_ShowsEnemyGauges;  // +0x86
    uint8_t m_ShowsBossGauge;    // +0x87
    uint8_t m_ShowsTextLog;      // +0x88
    uint8_t m_ShowsCombo;        // +0x89
    uint8_t m_ShowsSmallMap;     // +0x8A
    uint8_t m_HidesHud;          // +0x8B, all of these and the mark at +0x154
    uint8_t m_PlaysWithoutFocus; // +0x8C
    uint8_t m_SwitchesWeaponsQuickly; // +0x8D
    uint8_t m_DecidesWithA;      // +0x8E, 0 when A and B are exchanged
    uint8_t m_Unread8F[0x11];
    uint8_t m_InvertsCameraYaw;  // +0xA0
    uint8_t m_InvertsCameraPitch; // +0xA1
    uint8_t m_UnreadA2[2];
    int32_t m_CameraDistance;    // +0xA4
    int32_t m_CameraFightDistance; // +0xA8
    int32_t m_CameraYawSpeed;    // +0xAC
    int32_t m_CameraPitchSpeed;  // +0xB0
    int32_t m_CameraMagicYawSpeed; // +0xB4
    int32_t m_CameraMagicPitchSpeed; // +0xB8
    int32_t m_CameraFollowRate;  // +0xBC
    int32_t m_CameraHeightRate;  // +0xC0
    int32_t m_CameraYawRate;     // +0xC4
    int32_t m_CameraPitchRate;   // +0xC8
    int32_t m_CameraSwingSpeed;  // +0xCC
    int32_t m_CameraBossSpeed;   // +0xD0
    int32_t m_CameraSearchSpeed; // +0xD4
    int32_t m_CameraLockOnSpeed; // +0xD8
    uint8_t m_CameraShakes;      // +0xDC
    uint8_t m_CameraTurningPulls; // +0xDD
    uint8_t m_UnreadDE[2];
    int32_t m_Brightness;        // +0xE0, 0 to 10
    uint32_t m_WindowWidth;      // +0xE4
    uint32_t m_WindowHeight;     // +0xE8
    uint32_t m_WindowMode;       // +0xEC: the whole screen, a window without a frame, a window
    uint32_t m_GraphicsPreset;   // +0xF0: the player's own, high, middle, low
    uint8_t m_HasAntiAliasing;   // +0xF4
    uint8_t m_TextureFilter;     // +0xF5: 16 times, 8, 4, 2, none
    uint8_t m_ShadowQuality;     // +0xF6: high, middle, low
    uint8_t m_HasAmbientOcclusion; // +0xF7
    uint8_t m_HasReflections;    // +0xF8
    uint8_t m_HasDynamicResolution; // +0xF9
    uint8_t m_UnreadFA[2];
    uint32_t m_Detail;           // +0xFC, 0 to 3
    uint8_t m_Unread100[0xC];
    int32_t m_MusicVolume;       // +0x10C, 0 to 10, as the other three
    int32_t m_EffectVolume;      // +0x110
    int32_t m_SystemVolume;      // +0x114
    int32_t m_VoiceVolume;       // +0x118
    uint32_t m_SoundOutput;      // +0x11C: 0 one speaker, 1 two, 4 as the device has them
    uint8_t m_SoundsWithoutFocus; // +0x120
    uint8_t m_HasTitleMusic;     // +0x121, the setting for the title's music after an ending
    uint8_t m_HasAutoBattle;     // +0x122, for the easiest game only
    uint8_t m_PadLayout;         // +0x123: 0 the usual one, 1 to 6 for one hand, 7 the player's own
    uint8_t m_Unread124;
    uint8_t m_ActionButtons[15]; // +0x125, which button of the pad does what
    uint8_t m_ActionKeys[15];    // +0x134, KeyCode: the same for the keyboard
    uint8_t m_WalkKeys[4];       // +0x143, KeyCode: forward, back, left, right
    uint8_t m_OtherKeys[7];      // +0x147, KeyCode
    uint8_t m_Unread14E[5];
    uint8_t m_HasEmilsOrbs;      // +0x153: another look for the balls of magic
    uint8_t m_HidesTargetMark;   // +0x154
    uint8_t m_Unread155[0x18];
    uint8_t m_CameraSwingDelay;  // +0x16D
    uint8_t m_ExchangesSticks;   // +0x16E, the camera on the left one
    uint8_t m_DashesByItself;    // +0x16F
    uint8_t m_AutoBattle[AutoBattle_Count]; // +0x170
    uint8_t m_Unread176[0x12];
    uint8_t m_HasReadLastPages;  // +0x188: 0x140701040 (read)
    uint8_t m_Unread189[3];
    uint8_t m_HasAccomplishedD;  // +0x18C, by the name of the script's command that sets it: what for was not read
    uint8_t m_HasAccomplishedE;  // +0x18D
    uint8_t m_Unread18E[0x7FC2];
    uint8_t m_SwitchButton;      // +0x8150, ours, as the next one: InputBindings::StoreSwitchButton. 0, as in retail's files: the usual one
    uint8_t m_SwitchKey;         // +0x8151, InputBindings::StoreSwitchKey
    uint8_t m_HasOwnWindow;      // +0x8152, ours: OptionValue_OwnWindow or not, as the next one
    uint8_t m_StrikesAll;        // +0x8153, ours: OptionValue_StrikesAll or not. In the game's own files there is nothing here
    uint32_t m_Checksum;         // +0x8154, the sum of all bytes before it

    /** @brief A new player's. 0x1403B3030 (read, and compared with what it leaves behind), 0x1403B35B0 for the picture (read). */
    void Reset(uint32_t TextLanguage) noexcept;
};

static_assert(offsetof(SystemSaveData, m_SlotBits) == 0x6C && offsetof(SystemSaveData, m_TextLanguage) == 0x74);
static_assert(offsetof(SystemSaveData, m_DecidesWithA) == 0x8E && offsetof(SystemSaveData, m_HasTitleMusic) == 0x121);
static_assert(offsetof(SystemSaveData, m_HasBlood) == 0x64);
static_assert(offsetof(SystemSaveData, m_HasSubtitles) == 0x7C && offsetof(SystemSaveData, m_InvertsCameraYaw) == 0xA0);
static_assert(offsetof(SystemSaveData, m_CameraShakes) == 0xDC && offsetof(SystemSaveData, m_Brightness) == 0xE0);
static_assert(offsetof(SystemSaveData, m_HasDynamicResolution) == 0xF9 && offsetof(SystemSaveData, m_Detail) == 0xFC);
static_assert(offsetof(SystemSaveData, m_PadLayout) == 0x123 && offsetof(SystemSaveData, m_HidesTargetMark) == 0x154);
static_assert(offsetof(SystemSaveData, m_DashesByItself) == 0x16F && offsetof(SystemSaveData, m_AutoBattle) == 0x170);
static_assert(offsetof(SystemSaveData, m_WalkKeys) == 0x143 && offsetof(SystemSaveData, m_MusicVolume) == 0x10C);
static_assert(offsetof(SystemSaveData, m_ActionButtons) == 0x125 && offsetof(SystemSaveData, m_ActionKeys) == 0x134);
static_assert(offsetof(SystemSaveData, m_StrikesAll) == 0x8153 && offsetof(SystemSaveData, m_HasAccomplishedD) == 0x18C);
static_assert(offsetof(SystemSaveData, m_HasReadLastPages) == 0x188);
static_assert(offsetof(SystemSaveData, m_SwitchButton) == 0x8150 && offsetof(SystemSaveData, m_SwitchKey) == 0x8151);
static_assert(offsetof(SystemSaveData, m_HasClothes) == 0x50 && offsetof(SystemSaveData, m_HasEmilsOrbs) == 0x153);
static_assert(offsetof(SystemSaveData, m_Checksum) == 0x8154 && sizeof(SystemSaveData) == 0x8158);

/**
 * @brief Reads and writes the file with all of the player's save files. Class name from RTTI. The game's own file is only ever read, and
 * left to others at the same time.
 *
 * DELIBERATE DEVIATION: retail writes back what it has read, on a thread of its own (0x14007BA80, 0x1407C5E40). Ours writes into a folder
 * of its own, never into one that belongs to the game, and does it at once: it is done within a frame.
 */
class GameSaveDataManager
{
public:
    static constexpr int32_t kSlotCount = 7;
    static constexpr int32_t kMenuSlotCount = 3;  // that the menu shows at a time
    static constexpr int32_t kFirstOtherSlot = 3; // the second three, on the way to ending E

    enum class WriteResult : uint8_t
    {
        Written,
        NoFolder,    // there is none to write to
        GamesFolder, // it is, or may be, one of the game's
        Failed,
    };

    /** @brief The game's own. 0x1403BE760. */
    static GameSaveDataManager& GetInstance(void);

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

    /** @brief Where ours go if nobody says otherwise: CapgrasDelusion\save in the player's local data. */
    static std::filesystem::path GetDefaultFolder(void);

    /**
     * @brief Whether a folder is one of the game's, lies in one or next to its saves, behind whatever links: nothing may be written there.
     * One that cannot be made out counts as such.
     */
    static bool IsGamesFolder(const std::filesystem::path& Folder);

    /** @brief Where Write puts the file. Without one nothing is written. */
    void SetFolder(std::filesystem::path Folder) { m_Folder = std::move(Folder); }

    /** @brief The file in that folder, if there is a folder. */
    std::filesystem::path GetFilePath(void) const;

    /**
     * @brief The game as it stands becomes a save file, first in memory: 0x1403BE880 and 0x1403BEA20 (read, and compared byte for byte with
     * what they make). Without a file so far a new player's comes first.
     * @param SavePoint where the game goes on from it
     */
    void StoreSlot(int32_t Slot, GameSaveData& Block, int32_t SavePoint, uint32_t TextLanguage, const GameSaveDate& Date);

    /** @brief The save file that the player goes on with: loaded or saved last. 0x141207284 and 0x141207288. */
    void SetLastSlot(int32_t Slot) noexcept { m_LastSlot = Slot; }

    /**
     * @brief What the scripts do with the save files after the credits. 0x1403BF700 (read), and the settings that go back to a new
     * player's: 0x1403B31C0 (read).
     *
     * DELIBERATE DEVIATION: a copy of all of them goes into kKeptFolder first, and without the copy nothing is changed. And if the game was
     * never saved, the seventh is the game as it stands, where retail copies whatever the first place has.
     * @return whether it was done
     */
    bool CopyToSeventh(const GameSaveData& Game, uint32_t TextLanguage);

    /** @brief The same after other credits. 0x1403BF7D0 (read), and a copy before it as well. */
    bool KeepFirstThree(void);

    /**
     * @brief Writes all of it. The file that was there stays beside it as GAMEDATA.old.
     *
     * DELIBERATE DEVIATION: a file there that this session has neither read nor written, a damaged one for instance, is first copied into
     * a folder of its own beside the saves, kKeptFolder, under a name with the date. Nothing is ever deleted or written over in there, and
     * the log says what the copy is called. If it cannot be made, nothing is written.
     */
    WriteResult Write(void);

    static constexpr const wchar_t* kKeptFolder = L"kept";

    /** @brief The game goes back to a save file. 0x1403BE800 (read). */
    bool LoadSlot(int32_t Slot, GameSaveData& Block) const noexcept;

    /** @brief A save file as it is in memory, or null. */
    const GameSaveData* GetSlot(int32_t Slot) const noexcept;

    /** @brief The settings, to be changed. Without a file so far, a new player's: nothing is written before Write. */
    SystemSaveData& ChangeSettings(uint32_t TextLanguage);

    /** @brief Null when nothing is loaded. */
    const SystemSaveData* GetSystemData(void) const noexcept;

    /** @brief Whether the system data says that there is a save file in this place, 0 to 6. 0x1403BE800 (read). */
    bool HasSlot(int32_t Slot) const noexcept;

    /** @brief Whether that save file is whole. 0x1403BD7B0 (read). */
    bool IsSlotValid(int32_t Slot) const noexcept;

    /** @brief What the player is called in the file that was saved last; empty without one. Ours, for the choice of a chapter. */
    std::string FindNewestName(void) const;

    /** @brief What the title has to know; a new player's when nothing is loaded. */
    TitleSaveInfo GetTitleInfo(void) const noexcept;

private:
    void MakeNewFile(uint32_t TextLanguage);
    void UpdateChecksums(void) noexcept;
    void UpdateSystemChecksum(void) noexcept;

    /** @brief Whether only the sum of the settings is wrong in these bytes, and every save file in them is whole. */
    static bool HasOnlyOldSum(const std::vector<uint8_t>& Data) noexcept;
    WriteResult Keep(const std::vector<uint8_t>& Data, const GameSaveDate& Now) const;

    /** @brief A copy of all save files as they are now, before some of them go for good. False when it cannot be made. */
    bool KeepAll(void);

    SystemSaveData& ChangeSystemData(void) noexcept { return *reinterpret_cast<SystemSaveData*>(m_File.data()); }
    GameSaveData& ChangeSlot(int32_t Slot) noexcept;

    std::vector<uint8_t> m_File; // empty, or a whole file that has been checked
    std::filesystem::path m_Folder;
    int32_t m_LastSlot = 0;
    std::filesystem::path m_KnownFile; // whose bytes these are: read from there, or written to it last
};
