#pragma once

#include <cstdint>
#include <span>

#include "game/GameSaveData.h"

/**
 * @brief The player's way through the game, as it stands, and the copy to which a restart of the map goes back. In retail the two blocks
 * (0x144374A20 and 0x14437DC80) are part of a bigger object without type information; the name is ours.
 */
class GameProgress
{
public:
    /** @brief The scripts have two sets of flags and counters: the one of 2010, and one for what the new version added. */
    enum class Set : uint8_t
    {
        Game,
        Snow,
    };

    static constexpr int32_t kFlagCount = 2048;

    static GameProgress& GetInstance(void);

    /** @brief 0x1403BC5B0 (read). */
    void StartNewGame(void) noexcept;

    /** @brief 0x1403BBC10 (read). */
    void Backup(void) noexcept { m_Backup = m_Data; }

    /**
     * @brief Goes back to the copy. 0x1403BDB70 (read): what the player has in hand stays, as far as they already had it then, and so does
     * the time played.
     */
    void Restore(void) noexcept;

    const GameSaveData& GetData(void) const noexcept { return m_Data; }
    GameSaveData& GetData(void) noexcept { return m_Data; }

    /** @brief A number that is too high is never on. 0x1403B0B90 and 0x1403B0CF0 (read). */
    bool IsFlagOn(Set Which, int32_t Flag) const noexcept;

    /**
     * @brief 0x1403B0240, 0x1403B1CC0, 0x1403B0210 and 0x1403B1C90 (read). When a flag goes on that was off, retail also looks whether a
     * quest goes on with it (0x1403B9930), which is not built.
     */
    void SetFlag(Set Which, int32_t Flag, bool IsOn) noexcept;

    /** @brief 0 for a number that is too high. 0x1403B03F0 and 0x1403B06A0 (read). */
    int32_t GetCounter(Set Which, int32_t Counter) const noexcept;

    /** @brief One byte each: 256 is 0 again. 0x1403B1270 and 0x1403B18D0 (read). */
    void SetCounter(Set Which, int32_t Counter, int32_t Value) noexcept;

    /** @brief Whether a magic is learned, by its number; Kaine has other ones than her friend. Inlined in 0x1403BDB70 (read). */
    bool HasMagic(int32_t Magic) const noexcept;

    /** @brief 0x1403BD940 (read). */
    void SetMagic(int32_t Magic, bool IsLearned) noexcept;

    /** @brief What lies on one of the four buttons, by the number of the magic; 1 is to guard, 2 to dodge. 0x1403BBE60 (read). */
    int32_t GetMagicSlot(int32_t Slot) const noexcept;

    /** @brief 0x1406CC390 (read). Numbers that the person cannot have change nothing. */
    void SetMagicSlot(int32_t Slot, int32_t Magic) noexcept;

    /** @brief As in a new game, but always for the player, not for Kaine. 0x1403BDED0 (read). */
    void SetDefaultMagicSlots(void) noexcept;

    /** @brief All but guarding and dodging, always for the player. 0x1403BE030 (read). */
    void ClearMagicSlots(void) noexcept;

    /** @brief Kept in the save, too. 0x1403BBBD0 and 0x1403BDAA0 (read). */
    void KeepMagicSlots(void) noexcept;
    void RestoreMagicSlots(void) noexcept;

    /** @brief Whether the story is in its second half, with the grown man. Two flags; inlined in 0x1403C5A10 and many more (read). */
    bool IsSecondHalf(void) const noexcept;

    /** @brief What the book marks as new until the player has looked at it. Each has a function of its own in retail. */
    enum class News : uint8_t
    {
        Item,     // 0x1403BBCF0 and 0x1403BDFF0 (read)
        Weapon,   // 0x1403BBFF0 and 0x1403BE3B0
        Quest,    // 0x1403BBD60 and 0x1403BE150
        Word,     // 0x1403BC050 and 0x1403BE440
        Tutorial, // 0x1403BBF80 and 0x1403BE2F0
        Story,    // 0x1403BC010 and 0x1403BE3E0: four times the weapon, and the level
    };

    bool IsNew(News Kind, int32_t Number) const noexcept;
    void SetNew(News Kind, int32_t Number, bool IsNew) noexcept;

    /** @brief One of 128 words. Inlined in 0x1403C5080 (read). */
    bool KnowsWord(int32_t Word) const noexcept;

    /** @brief One of the pages about playing has been there. */
    bool HasSeenTutorial(int32_t Tutorial) const noexcept;

    /** @brief Whether the book's last page has anything on it. 0x1403BD840 (read). */
    bool HasFragment(void) const noexcept;

    /** @brief That a page about playing has been there: from then on it is in the menu. 0x1403BE570 (read). */
    void SetTutorialSeen(int32_t Tutorial) noexcept;

    /** @brief How many of an item there are. 0x1403BBDA0 (read). Numbers from 1000 on are weapons, which are not built. */
    int32_t GetItemCount(int32_t Item) const noexcept;

    /** @brief 0x1403BE1A0 (read), without the limit of each kind of item, which is in a table that is not built (0x1403B68C0). */
    void SetItemCount(int32_t Item, int32_t Count) noexcept;

    /**
     * @brief Some more of an item, as far as there is room. 0x1403B4B60 (read), but for weapons, and for the items of which there can be
     * only one or ten, by a table that is not built (0x1403B4810).
     * @return how many there are more now
     */
    int32_t AddItem(int32_t Item, int32_t Count) noexcept;

    /** @brief A weapon at a level, 0 to 3, or none; the one in hand cannot be taken away. 0x1403BE340 (read). */
    void SetWeaponLevel(int32_t Weapon, int32_t Level) noexcept;

    /** @brief One of the five, which remembers how many came before it. One that is there already changes nothing. 0x1403BDF30 (read). */
    void GiveCastleKey(int32_t Key) noexcept;

    /** @brief 0x1403BDA30 (read). */
    void TakeCastleKeys(void) noexcept;

    /** @brief The level of who is played, from 0. */
    int32_t GetLevel(void) const noexcept { return m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineLevel : m_Data.m_Level[0]; }

    /** @brief The player's own. 0x1403BBEC0 (read). */
    int32_t GetLife(void) const noexcept;

    /** @brief What it can be at the player's level: CPlayerParam's. */
    int32_t GetMaxLife(void) const noexcept;

    /** @brief Between nothing and the most. 0x140408410 (read). */
    void SetLife(int32_t Value) noexcept;

    /** @brief 0x1403BBA80 (read): between nothing and 9,999,999. */
    void AddMoney(int32_t Amount) noexcept;

private:
    GameProgress(void) noexcept { StartNewGame(); }

    /** @brief The flags of a kind of news. */
    std::span<uint64_t> GetNews(News Kind) noexcept;

    GameSaveData m_Data;
    GameSaveData m_Backup;
};
