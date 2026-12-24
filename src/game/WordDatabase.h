#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/TextDataMan.h"
#include "libtp/res/ResourcePack.h"

/** @brief A word that makes a magic, a weapon or an art of fighting better. 32 bytes in the file. */
struct WordRecord
{
    /** @brief In which of the two places it can stand. */
    enum Place : uint16_t
    {
        Place_Before = 1,
        Place_Behind = 2,
    };

    /** @brief What it makes better: the place of its number among m_Values. The names are those of the texts from 6110000 on. */
    enum class Effect : int16_t
    {
        Attack,
        Magic,
        MagicCost,
        ArmorBreak,
        GuardBreak,
        Strength,
        GuardResistance,
        Defence,
        MagicDefence,
        Experience,
        Drops,
        MagicRecovery,
        Count,
    };

    static constexpr size_t kEffects = static_cast<size_t>(Effect::Count);

    int16_t m_Number;
    uint16_t m_Places;
    Effect m_Effect;            // the one that its place in a list goes by; of all words that there are the only one
    int16_t m_Values[kEffects]; // in percent
    int16_t m_Condition;        // +0x1E: 0x1403C5360 (read) writes a text for it in the list of words

    /** @brief How strong its effect is. 0x1403C3810 (read). */
    int32_t GetValue(void) const noexcept { return m_Effect < Effect::Count ? m_Values[static_cast<size_t>(m_Effect)] : 0; }
};

static_assert(sizeof(WordRecord) == 32);

/** @brief Something that can have two words. */
struct WordTarget
{
    /** @brief The bits of the file. */
    enum Kind : uint16_t
    {
        Kind_Magic = 1,
        Kind_Weapon = 2,
        Kind_Art = 4, // to guard and to dodge
        Kind_All = Kind_Magic | Kind_Weapon | Kind_Art,
    };

    Kind m_Kind;
    int32_t m_Number; // of the magic (0x1403C6C40, read), or of the weapon
    int32_t m_Place;  // among GameSaveData::m_WordsBefore
};

/** @brief The words: which there are, and what the player has done with them. Object 0x1444269F0, without type information; our name. */
class WordDatabase
{
public:
    static constexpr const char* kPackName = "old_resource/struct2bin/word_edit_wepl";
    static constexpr int32_t kNone = -1;

    static WordDatabase& GetInstance(void);

    /** @brief The PACK must stay. 0x1403C6540 (read). */
    bool Load(const tp::res::ResourcePack& Pack);

    /** @brief The same from the file itself, which must stay. */
    bool Load(std::span<const uint8_t> File);
    void Clear(void) noexcept { m_Words = {}; }

    /** @brief Null for a number that is none. 0x1403C5030 (read). */
    const WordRecord* Find(int32_t Number) const noexcept;
    std::span<const WordRecord> GetWords(void) const noexcept { return m_Words; }

    /** @brief The text of its name, in nier_text.txd. In 0x1403C5820 (read). */
    static constexpr int32_t GetNameText(int32_t Number) noexcept { return kFirstName + Number * kNextText; }

    /** @brief The text of a target's name. 0x1403C6110 (read). */
    static int32_t GetNameText(const WordTarget& Target) noexcept;

    /** @brief What of these kinds the player has: magics and arts by number, weapons in an order of their own. 0x1403C5A10 (read). */
    static std::vector<WordTarget> FindTargets(uint32_t Kinds);

    static WordTarget GetWeapon(int32_t Weapon) noexcept;

    /** @brief What a word makes better, as a text with its sign: 6110000 and on. In 0x1403C3F70 (read). */
    static std::string Describe(const WordRecord& Word, const CTextDataMan& Texts);

    /** @brief The same for all words that a target has, and a line that says so if there is none. In 0x1403C3F70 (read). */
    std::vector<std::string> Describe(const WordTarget& Target, const CTextDataMan& Texts) const;

    /** @brief Whether a word does anything there. The table 0x140B90CE0, and the exception of 0x1403C38A0 (read). */
    static bool IsUseful(const WordRecord& Word, const WordTarget& Target) noexcept;

    /** @brief The word that a target has now, or kNone. */
    static int32_t Get(const WordTarget& Target, WordRecord::Place Where) noexcept;

    /** @brief 0x1403C69D0 (read). @param Word or kNone */
    void Set(const WordTarget& Target, WordRecord::Place Where, int32_t Word) const noexcept;

    /** @brief The strongest one for a target, kNone if there is none; the one it has stays when no other is stronger. 0x1403C38A0 (read). */
    int32_t FindBest(const WordTarget& Target, WordRecord::Place Where) const;

    /** @brief How many of all words the player knows, in percent. In 0x1405296D0 (read). */
    int32_t GetKnownShare(void) const noexcept;

private:
    static constexpr int32_t kFirstName = 8000000;
    static constexpr int32_t kNextText = 100;

    WordDatabase(void) = default;

    std::span<const WordRecord> m_Words;
};
