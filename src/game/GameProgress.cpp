#include "game/GameProgress.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/CPlayerParam.h"

static constexpr int32_t kFlagsPerWord = 64;

static bool IsInside(int32_t Number, size_t Count) noexcept
{
    return Number >= 0 && static_cast<size_t>(Number) < Count;
}

GameProgress& GameProgress::GetInstance(void)
{
    static GameProgress s_Instance;

    return s_Instance;
}

void GameProgress::StartNewGame(void) noexcept
{
    m_Data.Reset();
    m_Backup.Reset();
}

void GameProgress::Restore(void) noexcept
{
    static constexpr int32_t kKaineWeapon = 14;
    static constexpr int32_t kFirstChangedModel = 3; // the same person as three numbers before, in other clothes (inferred)
    const GameSaveData Before = m_Data;
    m_Data = m_Backup;
    m_Data.m_PlaySeconds = Before.m_PlaySeconds;

    const int32_t Weapon = Before.m_bIsKaineStory == 1 ? kKaineWeapon : Before.m_Weapon;

    if (IsInside(Weapon, GameSaveData::kWeaponCount) && m_Data.m_WeaponLevels[Weapon] >= 0)
    {
        m_Data.m_Weapon = m_Data.m_bIsKaineStory == 1 ? kKaineWeapon : Weapon;
    }

    const auto& MagicBefore = Before.m_bIsKaineStory == 1 ? Before.m_KaineMagicSlots : Before.m_MagicSlots;
    auto& Magic = m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineMagicSlots : m_Data.m_MagicSlots;

    for (size_t Slot = 0; Slot < GameSaveData::kMagicSlotCount; ++Slot)
    {
        if (MagicBefore[Slot] == 0 || HasMagic(MagicBefore[Slot]))
        {
            Magic[Slot] = MagicBefore[Slot];
        }
    }

    if (m_Data.m_PlayerModel >= kFirstChangedModel)
    {
        m_Data.m_PlayerModel -= kFirstChangedModel;
    }

    if (m_Data.m_bIsKaineStory == 1)
    {
        capgras::NotBuilt(0x1403BDD5F, "giving Kaine her strength back at a restart");
    }
}

bool GameProgress::IsFlagOn(Set Which, int32_t Flag) const noexcept
{
    const auto& Words = Which == Set::Game ? m_Data.m_Flags : m_Data.m_SnowFlags;

    return IsInside(Flag, kFlagCount) && ((Words[Flag / kFlagsPerWord] >> (Flag % kFlagsPerWord)) & 1) != 0;
}

void GameProgress::SetFlag(Set Which, int32_t Flag, bool IsOn) noexcept
{
    if (!IsInside(Flag, kFlagCount))
    {
        return;
    }

    uint64_t& Word = (Which == Set::Game ? m_Data.m_Flags : m_Data.m_SnowFlags)[Flag / kFlagsPerWord];
    const uint64_t Bit = 1ull << (Flag % kFlagsPerWord);

    if (IsOn && (Word & Bit) == 0)
    {
        capgras::NotBuilt(0x1403B9930, "quests that go on with a flag of the story");
    }

    Word = IsOn ? Word | Bit : Word & ~Bit;
}

int32_t GameProgress::GetCounter(Set Which, int32_t Counter) const noexcept
{
    const auto& Counters = Which == Set::Game ? m_Data.m_Counters : m_Data.m_SnowCounters;

    return IsInside(Counter, GameSaveData::kCounterCount) ? Counters[Counter] : 0;
}

void GameProgress::SetCounter(Set Which, int32_t Counter, int32_t Value) noexcept
{
    if (IsInside(Counter, GameSaveData::kCounterCount))
    {
        (Which == Set::Game ? m_Data.m_Counters : m_Data.m_SnowCounters)[Counter] = static_cast<uint8_t>(Value);
    }
}

static constexpr int32_t kFirstMagic = 1;
static constexpr int32_t kLastMagic = 10;
static constexpr int32_t kLastKaineMagic = 12; // hers begin at 0

bool GameProgress::HasMagic(int32_t Magic) const noexcept
{
    if (m_Data.m_bIsKaineStory == 1)
    {
        return Magic >= 0 && Magic <= kLastKaineMagic && m_Data.m_KaineMagic[Magic] != 0;
    }

    return Magic >= kFirstMagic && Magic <= kLastMagic && m_Data.m_Magic[Magic] != 0;
}

void GameProgress::SetMagic(int32_t Magic, bool IsLearned) noexcept
{
    if (m_Data.m_bIsKaineStory == 1)
    {
        if (Magic >= 0 && Magic <= kLastKaineMagic)
        {
            m_Data.m_KaineMagic[Magic] = IsLearned ? 1 : 0;
        }
    }
    else if (Magic >= kFirstMagic && Magic <= kLastMagic)
    {
        m_Data.m_Magic[Magic] = IsLearned ? 1 : 0;
    }
}

int32_t GameProgress::GetMagicSlot(int32_t Slot) const noexcept
{
    const auto& Slots = m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineMagicSlots : m_Data.m_MagicSlots;

    return IsInside(Slot, GameSaveData::kMagicSlotCount) ? Slots[Slot] : 0;
}

void GameProgress::SetMagicSlot(int32_t Slot, int32_t Magic) noexcept
{
    const bool IsKaine = m_Data.m_bIsKaineStory == 1;

    if (IsInside(Slot, GameSaveData::kMagicSlotCount) && Magic >= 0 && Magic <= (IsKaine ? kLastKaineMagic : kLastMagic))
    {
        (IsKaine ? m_Data.m_KaineMagicSlots : m_Data.m_MagicSlots)[Slot] = Magic;
    }
}

void GameProgress::SetDefaultMagicSlots(void) noexcept
{
    std::copy(std::begin(GameSaveData::kFirstMagicSlots), std::end(GameSaveData::kFirstMagicSlots), m_Data.m_MagicSlots);
}

void GameProgress::ClearMagicSlots(void) noexcept
{
    static constexpr int32_t kGuard = 1;
    static constexpr int32_t kDodge = 2;

    for (int32_t& Magic : m_Data.m_MagicSlots)
    {
        Magic = Magic == kGuard || Magic == kDodge ? Magic : 0;
    }
}

void GameProgress::KeepMagicSlots(void) noexcept
{
    std::copy(std::begin(m_Data.m_MagicSlots), std::end(m_Data.m_MagicSlots), m_Data.m_MagicSlotsKept);
}

void GameProgress::RestoreMagicSlots(void) noexcept
{
    for (int32_t Slot = 0; Slot < static_cast<int32_t>(GameSaveData::kMagicSlotCount); ++Slot)
    {
        SetMagicSlot(Slot, m_Data.m_MagicSlotsKept[Slot]);
    }
}

int32_t GameProgress::GetItemCount(int32_t Item) const noexcept
{
    const auto& Items = m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineItems : m_Data.m_Items;

    return IsInside(Item, GameSaveData::kItemCount) ? Items[Item] : 0;
}

int32_t GameProgress::AddItem(int32_t Item, int32_t Count) noexcept
{
    static constexpr int32_t kMost = 99;

    if (!IsInside(Item, GameSaveData::kItemCount))
    {
        return 0;
    }

    const int32_t Before = GetItemCount(Item);
    const int32_t After = std::clamp(Before + Count, Before, std::max(Before, kMost));
    SetItemCount(Item, After);

    return After - Before;
}

void GameProgress::SetItemCount(int32_t Item, int32_t Count) noexcept
{
    if (!IsInside(Item, GameSaveData::kItemCount))
    {
        return;
    }

    const auto Value = static_cast<uint8_t>(Count);
    (m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineItems : m_Data.m_Items)[Item] = Value;

    if (Value != 0)
    {
        m_Data.m_SeenItems[Item / kFlagsPerWord] |= 1ull << (Item % kFlagsPerWord);
    }
}

void GameProgress::SetWeaponLevel(int32_t Weapon, int32_t Level) noexcept
{
    static constexpr int32_t kLastLevel = 3;

    if (IsInside(Weapon, GameSaveData::kWeaponCount) && (Level >= 0 || m_Data.m_Weapon != Weapon))
    {
        m_Data.m_WeaponLevels[Weapon] = static_cast<int8_t>(std::clamp(Level, GameSaveData::kNone, kLastLevel));
    }
}

void GameProgress::GiveCastleKey(int32_t Key) noexcept
{
    if (IsInside(Key, GameSaveData::kFragmentCount) && m_Data.m_Fragments[Key] == GameSaveData::kNone)
    {
        m_Data.m_Fragments[Key] = static_cast<int8_t>(*std::ranges::max_element(m_Data.m_Fragments) + 1);
    }
}

void GameProgress::TakeCastleKeys(void) noexcept
{
    std::ranges::fill(m_Data.m_Fragments, static_cast<int8_t>(GameSaveData::kNone));
}

void GameProgress::SetTutorialSeen(int32_t Tutorial) noexcept
{
    static constexpr int32_t kTutorialCount = 128;

    if (Tutorial >= 0 && Tutorial < kTutorialCount)
    {
        m_Data.m_Tutorials[Tutorial / kFlagsPerWord] |= 1ull << (Tutorial % kFlagsPerWord);
    }
}

bool GameProgress::IsSecondHalf(void) const noexcept
{
    static constexpr int32_t kFlags[] = { 556, 918 };

    return std::ranges::any_of(kFlags, [this](int32_t Flag) { return IsFlagOn(Set::Game, Flag); });
}

/** @brief A flag among many in words of 64; a number that is too high is never on. */
static bool IsBitOn(std::span<const uint64_t> Words, int32_t Number) noexcept
{
    return IsInside(Number, Words.size() * kFlagsPerWord) && ((Words[Number / kFlagsPerWord] >> (Number % kFlagsPerWord)) & 1) != 0;
}

std::span<uint64_t> GameProgress::GetNews(News Kind) noexcept
{
    switch (Kind)
    {
    case News::Item:
        return m_Data.m_NewItems;
    case News::Weapon:
        return { &m_Data.m_NewWeapons, 1 };
    case News::Quest:
        return m_Data.m_NewQuests;
    case News::Word:
        return m_Data.m_NewWords;
    case News::Tutorial:
        return m_Data.m_NewTutorials;
    case News::Story:
        return m_Data.m_NewStories;
    }

    return {};
}

bool GameProgress::IsNew(News Kind, int32_t Number) const noexcept
{
    return IsBitOn(const_cast<GameProgress*>(this)->GetNews(Kind), Number);
}

void GameProgress::SetNew(News Kind, int32_t Number, bool IsNew) noexcept
{
    const std::span<uint64_t> Words = GetNews(Kind);

    if (IsInside(Number, Words.size() * kFlagsPerWord))
    {
        const uint64_t Bit = 1ull << (Number % kFlagsPerWord);
        uint64_t& Word = Words[Number / kFlagsPerWord];
        Word = IsNew ? Word | Bit : Word & ~Bit;
    }
}

bool GameProgress::KnowsWord(int32_t Word) const noexcept { return IsBitOn(m_Data.m_Words, Word); }

bool GameProgress::HasSeenTutorial(int32_t Tutorial) const noexcept { return IsBitOn(m_Data.m_Tutorials, Tutorial); }

bool GameProgress::HasFragment(void) const noexcept
{
    return std::ranges::any_of(m_Data.m_Fragments, [](int8_t Fragment) { return Fragment >= 0; });
}

int32_t GameProgress::GetLife(void) const noexcept
{
    return m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineLife : m_Data.m_Life[CPlayerParam::GetPlayedNumber()];
}

int32_t GameProgress::GetMaxLife(void) const noexcept { return CPlayerParam::GetPlayed().GetMaxLife(); }

void GameProgress::SetLife(int32_t Value) noexcept
{
    int32_t& Life = m_Data.m_bIsKaineStory == 1 ? m_Data.m_KaineLife : m_Data.m_Life[CPlayerParam::GetPlayedNumber()];
    Life = std::clamp(Value, 0, GetMaxLife());
}

void GameProgress::AddMoney(int32_t Amount) noexcept
{
    static constexpr int32_t kMost = 9999999;

    m_Data.m_Money = std::clamp(m_Data.m_Money + Amount, 0, kMost);
}
