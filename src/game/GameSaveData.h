#pragma once

#include <cstddef>
#include <cstdint>

/** @brief When a file was saved, in the player's own time. The numbers are those of Windows' SYSTEMTIME. 0x1407C3700 (read). */
struct GameSaveDate
{
    int16_t m_Year;
    int8_t m_Month;
    int8_t m_Day;
    int8_t m_Hour;
    int8_t m_Minute;
    int8_t m_Second;
    int8_t m_DayOfWeek;

    /** @brief 0x1407BF1B0 (read). */
    static GameSaveDate GetNow(void) noexcept;
};

static_assert(sizeof(GameSaveDate) == 8);

/**
 * @brief One save file: all that the game remembers of the player's way through it. The game works in this block itself (0x144374A20), and
 * saving writes it as it is. It has no type information; the names are ours, from the commands of the scripts that use them, and what
 * nothing that was read uses is called by its place.
 */
struct GameSaveData
{
    static constexpr uint32_t kVersion = 200;
    static constexpr int32_t kNone = -1;
    static constexpr size_t kFighterCount = 3;
    static constexpr size_t kItemCount = 768;
    static constexpr size_t kMagicSlotCount = 4;
    static constexpr int32_t kFirstMagicSlots[kMagicSlotCount] = { 0, 3, 1, 2 };
    static constexpr size_t kWeaponCount = 64;
    static constexpr size_t kWordTargets = 10 + kWeaponCount; // eight magics, two arts of fighting, then the weapons
    static constexpr size_t kFragmentCount = 5;
    static constexpr size_t kFishCount = 24;
    static constexpr size_t kFlagWords = 32;
    static constexpr size_t kCounterCount = 256;

    uint32_t m_Version;                          // +0x0000
    char m_Phase[32];                            // +0x0004: the script of the map, or of the next one
    int32_t m_Entrance;                          // +0x0024: the point where the player comes in
    int32_t m_PlayerModel;                       // +0x0028
    char m_PlayerName[32];                       // +0x002C
    int32_t m_Life[kFighterCount];               // +0x004C: of the player and two more
    float m_MagicPower[kFighterCount];           // +0x0058
    int32_t m_Level[kFighterCount];              // +0x0064: 0 is the first
    int32_t m_Experience[kFighterCount];         // +0x0070
    int32_t m_FightingStyles[kFighterCount];     // +0x007C: how the companions are to fight; the first is nobody's
    int32_t m_Weapon;                            // +0x0088
    int32_t m_WeaponsOfKinds[4];                 // +0x008C: the one of each kind that was chosen last; the last is the first Nier's
    int32_t m_Unread9C;                          // none
    int32_t m_MagicSlots[kMagicSlotCount];       // +0x00A0
    uint8_t m_Magic[12];                         // +0x00B0: which are learned, by their number, 1 to 10
    int32_t m_Money;                             // +0x00BC
    uint8_t m_Items[kItemCount];                 // +0x00C0: how many of each
    uint64_t m_SeenItems[kItemCount / 64];       // +0x03C0
    uint64_t m_NewItems[kItemCount / 64];        // +0x0420: a flag for each that the player has not looked at in the book yet
    int32_t m_Unread480[8];                      // none
    double m_PlaySeconds;                        // +0x04A0
    uint8_t m_Unread4A8[4];                      //
    int8_t m_WeaponLevels[kWeaponCount];         // +0x04AC: 0 to 3, or none
    uint8_t m_Unread4EC[4];                      //
    int32_t m_Unread4F0[2];                      // none
    uint64_t m_NewWeapons;                       // +0x04F8: as m_NewItems
    uint64_t m_Flags[kFlagWords];                // +0x0500
    uint8_t m_Counters[kCounterCount];           // +0x0600
    int32_t m_NextStepText;                      // +0x0700: what the player is to do next, in nier_text.txd
    int32_t m_NextStepItem;                      // +0x0704: what they need for it, none
    uint8_t m_NextStepItemCount;                 // +0x0708
    uint8_t m_Unread709[3];                      //
    int32_t m_MediatedQuest;                     // +0x070C
    float m_QuestPlace[2];                       // +0x0710: x and z of the mark on the map
    uint64_t m_NewQuests[4];                     // +0x0718: as m_NewItems
    uint64_t m_Words[2];                         // +0x0738: which words are known, a flag each
    uint64_t m_NewWords[2];                      // +0x0748: as m_NewItems
    int8_t m_WordsBefore[kWordTargets];          // +0x0758: the first word of each magic, weapon and art of fighting, or none
    int8_t m_WordsBehind[kWordTargets];          // +0x07A2: the second
    uint8_t m_Unread7EC[4];                      //
    uint64_t m_Tutorials[2];                     // +0x07F0: which pages about playing have been there, for the menu; a flag each
    uint64_t m_NewTutorials[2];                  // +0x0800: as m_NewItems
    uint32_t m_LoadingMessages;                  // +0x0810: a bit for each that may be shown while a map loads
    int32_t m_FishingLevel;                      // +0x0814
    double m_FishSizes[kFishCount];              // +0x0818: the largest one of each kind in centimetres, or none,
    double m_FishWeights[kFishCount];            // and the heaviest, in grams (0x140506766, read; which is which goes by the texts)

    struct Unread998
    {
        uint8_t m_Kind; // 255 for none
        uint8_t m_Unread01[23];
    } m_Unread998[15];

    uint8_t m_bHasWhiteBook;                     // +0x0B00
    uint8_t m_UnreadB01[167];                    //
    int8_t m_Fragments[kFragmentCount];          // +0x0BA8: the place of each on the book's last page, as they came, or none (0x1403BBCD0, read)
    uint8_t m_NewFragments;                      // +0x0BAD: a flag for each that the page has not shown yet
    uint8_t m_UnreadBAE[10];                     //
    uint8_t m_NewFish[kFishCount];               // +0x0BB8: whether the record of a fish has not been looked at yet
    uint8_t m_UnreadBD0[8];                      //
    uint8_t m_bIsQuickSave_maybe;                // +0x0BD8: only while a file is stored without the menu, which nothing asks for
    uint8_t m_UnreadBD9[87];                     //

    // What the new version added.
    uint64_t m_SnowFlags[kFlagWords];            // +0x0C30
    uint8_t m_SnowCounters[kCounterCount];       // +0x0D30
    int32_t m_bIsKaineStory;                     // +0x0E30: on the way to ending E, with items and magic of her own
    int32_t m_KaineLife;                         // +0x0E34, and what goes with it
    float m_KaineMagicPower;                     //
    int32_t m_KaineLevel;                        //
    int32_t m_KaineExperience;                   //
    uint8_t m_KaineItems[kItemCount];            // +0x0E44
    int32_t m_KaineMagicSlots[kMagicSlotCount];  // +0x1144
    uint8_t m_KaineMagic[16];                    // +0x1154: by number, 0 to 12
    uint8_t m_Unread1164[26];                    //
    GameSaveDate m_Date;                         // +0x117E: of the save; a new game has 255 in all but the last byte
    uint8_t m_Unread1186[2];                     //
    int32_t m_MagicSlotsKept[kMagicSlotCount];   // +0x1188: those of +0xA0 while a script has set others

    struct Unread1198
    {
        int32_t m_Seconds_maybe; // a day
        int32_t m_Unread04;
        int32_t m_Unread08; // none
    } m_Unread1198[12];

    uint64_t m_NewStories[4];                    // +0x1228: as m_NewItems, four of them for each weapon
    uint64_t m_SnowLoadingMessages;              // +0x1248
    uint8_t m_Unread1250[0x8000];                //
    uint32_t m_Checksum;                         // +0x9250: the sum of the bytes before the additions, 0xC20 of them
    uint8_t m_Unread9254[12];                    //

    /** @brief A new game. 0x1403BC6F0 and 0x1403BC080 (read, and compared with what they leave behind). */
    void Reset(void) noexcept;
};

static_assert(sizeof(GameSaveData) == 37472);
static_assert(offsetof(GameSaveData, m_Life) == 0x4C && offsetof(GameSaveData, m_KaineLife) == 0xE34);
static_assert(offsetof(GameSaveData, m_Tutorials) == 0x7F0);
static_assert(offsetof(GameSaveData, m_Weapon) == 0x88 && offsetof(GameSaveData, m_MagicSlots) == 0xA0);
static_assert(offsetof(GameSaveData, m_Items) == 0xC0 && offsetof(GameSaveData, m_PlaySeconds) == 0x4A0);
static_assert(offsetof(GameSaveData, m_WeaponLevels) == 0x4AC && offsetof(GameSaveData, m_Flags) == 0x500);
static_assert(offsetof(GameSaveData, m_MediatedQuest) == 0x70C && offsetof(GameSaveData, m_LoadingMessages) == 0x810);
static_assert(offsetof(GameSaveData, m_NewItems) == 0x420 && offsetof(GameSaveData, m_NewWeapons) == 0x4F8);
static_assert(offsetof(GameSaveData, m_WordsBefore) == 0x758 && offsetof(GameSaveData, m_WordsBehind) == 0x7A2);
static_assert(offsetof(GameSaveData, m_NewFragments) == 0xBAD && offsetof(GameSaveData, m_NewFish) == 0xBB8);
static_assert(offsetof(GameSaveData, m_NewStories) == 0x1228);
static_assert(offsetof(GameSaveData, m_bHasWhiteBook) == 0xB00 && offsetof(GameSaveData, m_SnowFlags) == 0xC30);
static_assert(offsetof(GameSaveData, m_Fragments) == 0xBA8);
static_assert(offsetof(GameSaveData, m_KaineItems) == 0xE44 && offsetof(GameSaveData, m_KaineMagic) == 0x1154);
static_assert(offsetof(GameSaveData, m_bIsQuickSave_maybe) == 0xBD8 && offsetof(GameSaveData, m_Date) == 0x117E);
static_assert(offsetof(GameSaveData, m_Unread1198) == 0x1198 && offsetof(GameSaveData, m_Checksum) == 0x9250);
