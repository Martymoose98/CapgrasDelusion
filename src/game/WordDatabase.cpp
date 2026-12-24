#include "game/WordDatabase.h"

#include <algorithm>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/WeaponMan.h"

/** @brief The file has two others in it, one behind the other. */
struct WordFileHeader
{
    static constexpr uint32_t kMagic = 0x794B504B; // "KPKy"

    uint32_t m_Magic;
    int32_t m_Count;
    int32_t m_Unknown_08;
    uint32_t m_TargetsOffset;
    uint32_t m_WordsOffset;
};

/** @brief The head of the part with the words. */
struct WordPartHeader
{
    static constexpr uint32_t kMagic = 0x00444557; // "WED"
    static constexpr int32_t kVersion = 20090707;

    uint32_t m_Magic;
    int32_t m_Version;
    int32_t m_Count;
    int32_t m_Unknown_0C;
};

static_assert(sizeof(WordPartHeader) == 16);

static constexpr const char* kFileName = "word_edit.wepl";

/** @brief The numbers of magics: the first two are what the arts of fighting have there. */
static constexpr int32_t kFirstArt = 1;
static constexpr int32_t kFirstMagic = 3;
static constexpr int32_t kLastMagic = 10;

/** @brief The places in the save go by the number of the magic, less one; the weapons follow. In 0x1403C69D0 (read). */
static constexpr int32_t kFirstWeaponPlace = 10;

WordDatabase& WordDatabase::GetInstance(void)
{
    static WordDatabase s_Instance;

    return s_Instance;
}

bool WordDatabase::Load(const tp::res::ResourcePack& Pack)
{
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(kFileName));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in its PACK", kFileName);
        return false;
    }

    return Load(pFile->GetHeader());
}

bool WordDatabase::Load(std::span<const uint8_t> File)
{
    m_Words = {};

    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* const pHeader = reinterpret_cast<const WordFileHeader*>(File.data());

    if (!Bytes.Contains(pHeader, sizeof(*pHeader)) || pHeader->m_Magic != WordFileHeader::kMagic || pHeader->m_WordsOffset > File.size())
    {
        capgras::Log("%s is of another kind", kFileName);
        return false;
    }

    const auto* const pPart = reinterpret_cast<const WordPartHeader*>(File.data() + pHeader->m_WordsOffset);

    if (!Bytes.Contains(pPart, sizeof(*pPart)) || pPart->m_Magic != WordPartHeader::kMagic ||
        pPart->m_Version != WordPartHeader::kVersion || pPart->m_Count < 0)
    {
        capgras::Log("%s has words of another kind or version", kFileName);
        return false;
    }

    const auto* const pFirst = reinterpret_cast<const WordRecord*>(pPart + 1);

    if (!Bytes.ContainsArray(pFirst, static_cast<uint32_t>(pPart->m_Count)))
    {
        capgras::Log("%s is cut off", kFileName);
        return false;
    }

    m_Words = { pFirst, static_cast<size_t>(pPart->m_Count) };

    return true;
}

const WordRecord* WordDatabase::Find(int32_t Number) const noexcept
{
    const auto Found = std::ranges::find(m_Words, Number, [](const WordRecord& One) { return static_cast<int32_t>(One.m_Number); });

    return Found != m_Words.end() ? &*Found : nullptr;
}

int32_t WordDatabase::GetNameText(const WordTarget& Target) noexcept
{
    static constexpr int32_t kMagicNames = 5000000;

    if (Target.m_Kind != WordTarget::Kind_Weapon)
    {
        return kMagicNames + Target.m_Number * kNextText;
    }

    const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(Target.m_Number);

    return pWeapon != nullptr ? pWeapon->m_NameText : 0;
}

WordTarget WordDatabase::GetWeapon(int32_t Weapon) noexcept { return { WordTarget::Kind_Weapon, Weapon, kFirstWeaponPlace + Weapon }; }

std::string WordDatabase::Describe(const WordRecord& Word, const CTextDataMan& Texts)
{
    static constexpr int32_t kFirstEffect = 6110000;
    static constexpr int32_t kPlus = 6113000;
    static constexpr int32_t kMinus = 6113100;
    static constexpr int32_t kPercent = 6113400;

    const bool IsCost = Word.m_Effect == WordRecord::Effect::MagicCost; // less is better

    return Texts.Get(kFirstEffect + static_cast<int32_t>(Word.m_Effect) * kNextText) + Texts.Get(IsCost ? kMinus : kPlus) +
           std::to_string(Word.GetValue()) + Texts.Get(kPercent);
}

std::vector<std::string> WordDatabase::Describe(const WordTarget& Target, const CTextDataMan& Texts) const
{
    static constexpr int32_t kNothing = 6101500;

    std::vector<std::string> Lines;

    for (const WordRecord::Place Where : { WordRecord::Place_Before, WordRecord::Place_Behind })
    {
        if (const WordRecord* const pWord = Find(Get(Target, Where)); pWord != nullptr && IsUseful(*pWord, Target))
        {
            Lines.push_back(Describe(*pWord, Texts));
        }
    }

    if (Lines.empty())
    {
        Lines.push_back(Texts.Get(kNothing));
    }

    return Lines;
}

/** @brief The weapons that the player has. Two of the new version's own stay out until the story is far enough (0x1403C5A10, read). */
static std::vector<WordTarget> FindWeapons(void)
{
    // The large sword and the spear that were an addition: the boy cannot use them.
    static constexpr int32_t kLaterWeapons[] = { 29, 50 };

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<WordTarget> Weapons;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        const bool IsLater = std::ranges::find(kLaterWeapons, Weapon) != std::end(kLaterWeapons);

        if (WeaponMan::GetInstance().FindSpec(Weapon) != nullptr && Progress.GetData().m_WeaponLevels[Weapon] >= 0 &&
            (!IsLater || Progress.IsSecondHalf()))
        {
            Weapons.push_back(WordDatabase::GetWeapon(Weapon));
        }
    }

    const auto GetOrder = [](const WordTarget& One) { return WeaponMan::GetInstance().FindSpec(One.m_Number)->m_Order; };
    std::ranges::stable_sort(Weapons, {}, GetOrder);

    return Weapons;
}

std::vector<WordTarget> WordDatabase::FindTargets(uint32_t Kinds)
{
    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<WordTarget> Targets;

    const auto AddMagics = [&Progress, &Targets](WordTarget::Kind Kind, int32_t First, int32_t Last)
    {
        for (int32_t Magic = First; Magic <= Last; ++Magic)
        {
            if (Progress.HasMagic(Magic))
            {
                Targets.push_back({ Kind, Magic, Magic - 1 });
            }
        }
    };

    if ((Kinds & WordTarget::Kind_Magic) != 0)
    {
        AddMagics(WordTarget::Kind_Magic, kFirstMagic, kLastMagic);
    }

    if ((Kinds & WordTarget::Kind_Weapon) != 0)
    {
        const std::vector<WordTarget> Weapons = FindWeapons();
        Targets.insert(Targets.end(), Weapons.begin(), Weapons.end());
    }

    if ((Kinds & WordTarget::Kind_Art) != 0)
    {
        AddMagics(WordTarget::Kind_Art, kFirstArt, kFirstMagic - 1);
    }

    return Targets;
}

bool WordDatabase::IsUseful(const WordRecord& Word, const WordTarget& Target) noexcept
{
    using Effect = WordRecord::Effect;

    // For which kinds each effect does something: 0x140B90CE0 (measured).
    static constexpr uint32_t kKinds[] = { 2, 1, 1, 3, 2, 4, 4, 4, 4, 3, 3, 4 };

    static_assert(std::size(kKinds) == WordRecord::kEffects);

    static constexpr int32_t kMagicWithoutBlows = 9;

    if (Word.m_Effect < Effect::Attack || Word.m_Effect >= Effect::Count ||
        (kKinds[static_cast<size_t>(Word.m_Effect)] & Target.m_Kind) == 0)
    {
        return false;
    }

    // One magic hits nobody: only its cost can be better.
    return Target.m_Kind != WordTarget::Kind_Magic || Target.m_Number != kMagicWithoutBlows || Word.m_Effect == Effect::MagicCost;
}

int32_t WordDatabase::Get(const WordTarget& Target, WordRecord::Place Where) noexcept
{
    const GameSaveData& Data = GameProgress::GetInstance().GetData();

    return (Where == WordRecord::Place_Before ? Data.m_WordsBefore : Data.m_WordsBehind)[Target.m_Place];
}

void WordDatabase::Set(const WordTarget& Target, WordRecord::Place Where, int32_t Word) const noexcept
{
    GameSaveData& Data = GameProgress::GetInstance().GetData();

    if (Word == kNone || Find(Word) != nullptr)
    {
        (Where == WordRecord::Place_Before ? Data.m_WordsBefore : Data.m_WordsBehind)[Target.m_Place] = static_cast<int8_t>(Word);
    }
}

/** @brief Of two words that are equally strong the one whose effect has the lower rank is better. 0x1403C3280 (read). */
static int32_t GetRank(const WordRecord& Word) noexcept
{
    static constexpr int32_t kRanks[] = { 0, 2, 0, 3, 1, 5, 4, 3, 4, 1, 2, 5 };

    static_assert(std::size(kRanks) == WordRecord::kEffects);

    return Word.m_Effect < WordRecord::Effect::Count ? kRanks[static_cast<size_t>(Word.m_Effect)] : 0;
}

int32_t WordDatabase::FindBest(const WordTarget& Target, WordRecord::Place Where) const
{
    const WordRecord* pBest = Find(Get(Target, Where));

    if (pBest != nullptr && !IsUseful(*pBest, Target))
    {
        pBest = nullptr;
    }

    for (const WordRecord& Word : m_Words)
    {
        if ((Word.m_Places & Where) == 0 || !GameProgress::GetInstance().KnowsWord(Word.m_Number) || !IsUseful(Word, Target))
        {
            continue;
        }

        const bool IsBetter = pBest == nullptr || Word.GetValue() > pBest->GetValue() ||
                              (Word.GetValue() == pBest->GetValue() && GetRank(Word) < GetRank(*pBest));
        pBest = IsBetter ? &Word : pBest;
    }

    return pBest != nullptr ? pBest->m_Number : kNone;
}

int32_t WordDatabase::GetKnownShare(void) const noexcept
{
    static constexpr int32_t kPercent = 100;

    const auto IsKnown = [](const WordRecord& Word) { return GameProgress::GetInstance().KnowsWord(Word.m_Number); };

    return m_Words.empty() ? 0 : static_cast<int32_t>(kPercent * std::ranges::count_if(m_Words, IsKnown) / std::ssize(m_Words));
}
