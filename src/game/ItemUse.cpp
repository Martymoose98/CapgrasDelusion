#include "game/ItemUse.h"

#include <algorithm>
#include <optional>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CItemDatabase.h"
#include "game/CPlayerParam.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "game/TaskSound.h"

using Kind = ItemEffect::Kind;

/** @brief What the player gets out of it, by retail's numbers (0x1406CF970). */
enum class Benefit : int32_t
{
    Heal = 0,
    HealForAWhile = 1, // of no thing in the file
    Attack = 2,
    MagicAttack = 3,
    Defence = 4,
    MagicDefence = 5,
    Cure = 6,
    Revive = 7, // the companions
    Fish = 13,
};

/** @brief With its number, and for how many seconds. */
struct Dose
{
    Benefit m_Benefit;
    int32_t m_Value = 0;
    float m_Seconds = 0.0f;
};

static constexpr uint32_t GetBit(Kind Which) noexcept { return 1u << static_cast<uint32_t>(Which); }

/** @brief By which kinds of effects are there together. In 0x1403B6FB0 (read). */
static std::optional<Dose> FindDose(const ItemRecord& Item)
{
    static constexpr float kPercent = 100.0f;

    const auto MakeLasting = [&Item](Benefit What, Kind Which)
    { return Dose{ What, static_cast<int32_t>(Item.GetEffect(Which)), Item.GetEffect(Kind::Seconds) }; };

    switch (Item.GetEffectKinds())
    {
    case GetBit(Kind::Life):
        return Dose{ Benefit::Heal, static_cast<int32_t>(Item.GetEffect(Kind::Life)) };

    case GetBit(Kind::LifePercent):
    {
        const auto Percent = static_cast<int32_t>(Item.GetEffect(Kind::LifePercent));

        return Dose{ Benefit::Heal, Percent * CPlayerParam::Get(0).GetMaxLife() / static_cast<int32_t>(kPercent) };
    }

    case GetBit(Kind::Life) | GetBit(Kind::Seconds):
        return MakeLasting(Benefit::HealForAWhile, Kind::Life);

    case GetBit(Kind::Attack) | GetBit(Kind::Seconds):
        return MakeLasting(Benefit::Attack, Kind::Attack);

    case GetBit(Kind::MagicAttack) | GetBit(Kind::Seconds):
        return MakeLasting(Benefit::MagicAttack, Kind::MagicAttack);

    case GetBit(Kind::Defence) | GetBit(Kind::Seconds):
        return MakeLasting(Benefit::Defence, Kind::Defence);

    case GetBit(Kind::MagicDefence) | GetBit(Kind::Seconds):
        return MakeLasting(Benefit::MagicDefence, Kind::MagicDefence);

    case GetBit(Kind::Cure):
        return Dose{ Benefit::Cure };

    case GetBit(Kind::Revive):
        return Dose{ Benefit::Revive };

    case GetBit(Kind::Bait):
        return Dose{ Benefit::Fish };

    default:
        return std::nullopt;
    }
}

/** @brief 0x1406B6C00 (read), as far as it is built: healing needs a wound, and what is not built cannot be used yet. */
static bool WouldHelp(const Dose& Given) noexcept
{
    const CPlayerParam& Player = CPlayerParam::Get(0);

    if (Given.m_Benefit != Benefit::Heal)
    {
        capgras::NotBuilt(0x14063E6D0, "things that raise attack or defence for a while, cure, revive the others, or are bait");
        return false;
    }

    return Player.GetLife() > 0 && Player.GetLife() < Player.GetMaxLife();
}

bool ItemUse::IsUsable(const ItemRecord& Item) noexcept
{
    const bool IsBait = (Item.m_Flags & ItemRecord::Flag_Fishing) != 0 && (Item.GetEffectKinds() & GetBit(Kind::Bait)) != 0;

    return (Item.m_Flags & ItemRecord::Flag_Usable) != 0 || IsBait;
}

bool ItemUse::HasUsable(void) noexcept
{
    return std::ranges::any_of(CItemDatabase::GetInstance().GetRecords(),
                               [](const ItemRecord& Item)
                               {
                                   return (Item.m_Flags & ItemRecord::Flag_Usable) != 0 &&
                                          GameProgress::GetInstance().GetItemCount(Item.m_Number) > 0;
                               });
}

bool ItemUse::CanUse(int32_t Item) noexcept
{
    const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Item);

    if (pItem == nullptr || !IsUsable(*pItem) || GameProgress::GetInstance().GetItemCount(Item) == 0)
    {
        return false;
    }

    const std::optional<Dose> Given = FindDose(*pItem);

    return Given && WouldHelp(*Given);
}

bool ItemUse::Use(int32_t Item)
{
    static constexpr uint32_t kHealEffect = 12;
    static constexpr int32_t kHealPlace = 610; // on the player: 0x1400DF3F0 (read) asks slot 194 for it
    static constexpr uint32_t kUseSound = 21;

    if (!CanUse(Item))
    {
        return false;
    }

    const Dose Given = *FindDose(*CItemDatabase::GetInstance().Find(Item));
    CPlayerParam& Player = CPlayerParam::Get(0);
    Player.SetLife(Player.GetLife() + Given.m_Value);

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        SnowEffectMan::GetInstance().CreateByNumber(kHealEffect, pPlayer->GetPartPlace(kHealPlace));
        capgras::NotBuilt(0x1406C9890, "what the player says when they have used a thing");
    }

    TaskSound::GetInstance().PlaySe(kUseSound);
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.SetItemCount(Item, Progress.GetItemCount(Item) - 1);

    return true;
}
