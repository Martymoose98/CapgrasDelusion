#pragma once

#include <cstdint>
#include <span>

#include "libtp/res/ResourcePack.h"

/** @brief What a thing does, with a number. Which kinds go together says what happens (ItemUse). */
struct ItemEffect
{
    enum class Kind : int32_t
    {
        Life = 0, // in no record of the file
        LifePercent = 1,
        Seconds = 2, // how long one of Attack to MagicDefence lasts
        Revive = 5,
        Attack = 6, // the names of the four are inferred from what they are called in the game
        MagicAttack = 7,
        Defence = 8,
        MagicDefence = 9,
        Cure = 10,
        Bait = 12, // for fishing: worms, small fish and a lure have it
        Paper = 17, // 1 for letters, 2 for reports, which have another picture in the book (0x1404FCB90, read)
    };

    Kind m_Kind;
    float m_Value; // -9999 where the kind says it all
};

/** @brief A thing that the player can have. 64 bytes in the file; what is not named was not read. */
struct ItemRecord
{
    /** @brief What it is; one bit in each record (measured). */
    enum Flag : uint32_t
    {
        Flag_Usable = 0x01,
        Flag_Garden = 0x02,  // seeds, what makes them grow, and the harvest
        Flag_Fishing = 0x04, // bait and fish
        Flag_Material = 0x08,
        Flag_Document = 0x10,
        Flag_Key = 0x20,
        Flag_Map = 0x40,
        Flag_Single = 0xF0,  // documents, keys, maps and weapons: there is one of each
    };

    static constexpr size_t kMaxEffects = 4;

    int32_t m_Number;
    uint32_t m_Flags;
    int32_t m_Unknown_08;      // 1 for 27 things that are worth more than others of their kind
    int32_t m_NameText;        // in nier_text.txd; 0x1403B5D70 (read)
    int32_t m_DescriptionText; // 0x1403B5C20 (read)
    int32_t m_SellPrice;       // which of the two is which is inferred: this one is the lower one. -1 for none
    int32_t m_BuyPrice;
    int32_t m_EffectCount;
    ItemEffect m_Effects[kMaxEffects];

    std::span<const ItemEffect> GetEffects(void) const noexcept;

    /** @brief A bit for each kind that is there. 0x1403B5E40 (read). */
    uint32_t GetEffectKinds(void) const noexcept;

    /** @brief The number of a kind, or 0. 0x1403B5E80 (read). */
    float GetEffect(ItemEffect::Kind Which) const noexcept;

    /** @brief How many of them the player can have. In 0x1403B6B20 (read). */
    int32_t GetMostCount(void) const noexcept;
};

static_assert(sizeof(ItemRecord) == 64);

/** @brief All things of the game, by number. Class name from its own error messages (0x1403B48A0). */
class CItemDatabase
{
public:
    static constexpr const char* kPackName = "snow/struct2bin/nier_item_itdll";

    static CItemDatabase& GetInstance(void);

    /** @brief 0x1403B48A0 (read). The PACK must stay. */
    bool Load(const tp::res::ResourcePack& Pack);

    /** @brief The same from the file itself, which has to stay. */
    bool Load(std::span<const uint8_t> Bytes);
    void Clear(void) noexcept { m_Records = {}; }

    /** @brief Null for a number that is none. A part of 0x1403B4810 (read). */
    const ItemRecord* Find(int32_t Number) const noexcept;

    std::span<const ItemRecord> GetRecords(void) const noexcept { return m_Records; }

private:
    CItemDatabase(void) = default;

    std::span<const ItemRecord> m_Records;
};
