#include "game/ScriptCommands.h"
#include "game/StateActionBoxMove.h"

#include <algorithm>
#include <cmath>

#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/CPlayerParam.h"
#include "game/CScriptMan.h"
#include "game/GameProgress.h"
#include "game/PadShakes.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/WeaponMan.h"

/** @brief Commands that change what the player can do, whom they aim at and how they are, beyond what they may do at all. */

using snow::ActorPlayable;
using Free = snow::TargetFinder::Free;
using Parameters = Param::ParameterSetAccessor;

static ActorPlayable* GetPlayer(void) noexcept { return snow::PlayableManager::GetInstance().GetPlayer(); }

// ---- the automatic battle ---------------------------------------------------------------------------------------------------------------

/** @brief One thing that the automatic battle leaves alone from now on. 0x1406FC670 and six like it, with 0x1405366E0 (read). */
template <ActorPlayable::AutoBattleBit... Bits>
static void InhibitAutoBattle(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetAutoBattleInhibited(pPlayer->GetAutoBattleInhibited() | (0u | ... | Bits));
    }
}

/** @brief 0x1406F3330 (read). */
static void AllowAutoBattle(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetAutoBattleInhibited(0);
    }
}

// ---- whom the player aims at ------------------------------------------------------------------------------------------------------------

/** @brief 0x1406FFBD0 and 0x1406FFC10 (read): a number above 3 changes nothing. */
template <void (snow::TargetFinder::*Function)(Free) noexcept>
static void SetFree(ScriptCall& Call)
{
    const int32_t Whom = Call.GetInt(0);
    ActorPlayable* const pPlayer = GetPlayer();

    if (pPlayer != nullptr && Whom >= 0 && Whom <= static_cast<int32_t>(Free::Everybody))
    {
        (pPlayer->GetTargetFinder().*Function)(static_cast<Free>(Whom));
    }
}

/** @brief 0x1406FF5F0 (read). */
static void LockOnTo(ScriptCall& Call)
{
    ActorPlayable* const pPlayer = GetPlayer();
    const CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0));

    if (pPlayer != nullptr && pActor != nullptr)
    {
        pPlayer->GetTargetFinder().Lock(*pActor);
    }
}

/**
 * @brief Whether the player is locked on to just that one. 0x1406ED7C0 (read), which says that there is an answer and forgets to write it;
 * the script asks for 1.
 */
static void IsLockedOnTo(ScriptCall& Call)
{
    const ActorPlayable* const pPlayer = GetPlayer();
    const CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0));
    const snow::TargetFinder::Target* const pBest =
        pPlayer != nullptr && pPlayer->IsLockedOn() ? pPlayer->GetTargetFinder().GetBest() : nullptr;

    Call.Answer(pBest != nullptr && pActor != nullptr && pBest->m_Actor == pActor->GetHandle() ? 1 : 0);
}

// ---- body -------------------------------------------------------------------------------------------------------------------------------

/** @brief How much room the player needs between walls; below 0 their usual one. 0x1406FED90 (read). */
static void SetCollisionRadius(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetOwnRadius(Call.GetFloat(0));
    }
}

/** @brief How fast the player's motions go. 0x140700800 with 0x14066DAE0 (read): the first three of the factors, with no time to get there. */
static void SetMotionSpeed(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetMotionWork().SetLastingSpeed(Call.GetFloat(0));
    }
}

/**
 * @brief The player stands at once, on the floor below. 0x1406FF6F0 with 0x1406CBF80 (read). What a script does with the player goes on
 * afterwards. Not built: what they carry falls down.
 */
static void StandAtOnce(ScriptCall&)
{
    static constexpr float kDepth = 500.0f; // as when somebody is put somewhere
    static constexpr float kAbove = 0.05f;

    ActorPlayable* const pPlayer = GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    pPlayer->StopAutoWalk();
    pPlayer->PutOnFloor(kDepth, false, kAbove);
    pPlayer->StandStill();
    pPlayer->GetController() = {};
}

/** @brief To where the player looks: x and z of a place. 0x1406FF1D0 (read). */
static void TurnToPlace(ScriptCall& Call)
{
    ActorPlayable* const pPlayer = GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    const tp::K_MATH::CVector From = pPlayer->GetPosition();
    const float X = Call.GetFloat(0) - From.m_X;
    const float Z = Call.GetFloat(1) - From.m_Z;

    if (X != 0.0f || Z != 0.0f)
    {
        pPlayer->SetYaw(std::atan2(X, Z));
    }
}

/** @brief Hits do all that they do, but life stays. 0x1406FFFC0 (read); it is asked for in 0x1406C7B90. */
static void KeepLife(ScriptCall& Call)
{
    ActorPlayable* const pPlayer = GetPlayer();

    if (Parameters* const pNumbers = pPlayer != nullptr ? pPlayer->GetParameters() : nullptr)
    {
        pNumbers->SetFlag(Parameters::Flag_KeepsLife, Call.GetInt(0) != 0);
    }
}

/** @brief The player goes on while all others are held. 0x1406FF760 (read). */
static void SetIgnoresPause(ScriptCall& Call) { snow::PlayableManager::GetInstance().SetIgnoresPause(Call.GetInt(0) != 0); }

// ---- what the player has ----------------------------------------------------------------------------------------------------------------

/** @brief From 1 on; -1 without a player. 0x1406EBA20 (read). */
static void GetLevel(ScriptCall& Call)
{
    Call.Answer(GetPlayer() != nullptr ? CPlayerParam::Get(0).GetLevel() + 1 : -1);
}

/** @brief The number of the weapon in hand as a thing: with its level. 0x1406EACA0 (read). */
static void GetWeaponInHand(ScriptCall& Call)
{
    const int32_t Weapon = WeaponMan::GetChosen();
    const int32_t Level = GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon];

    Call.Answer(Level >= 0 ? WeaponMan::kFirstItem + Level * WeaponMan::kItemsPerLevel + Weapon : -1);
}

/** @brief How many different weapons the player has. 0x1406EB110 with 0x1403B5B50 (read): only those that are in the table count. */
static void CountWeapons(ScriptCall& Call)
{
    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    int32_t Count = 0;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        Count += WeaponMan::GetInstance().FindSpec(Weapon) != nullptr && Data.m_WeaponLevels[Weapon] >= 0 ? 1 : 0;
    }

    Call.Answer(Count);
}

/** @brief 0x1406FE390 (read), without the achievement for a million. */
static void SetMoney(ScriptCall& Call)
{
    static constexpr int32_t kMost = 9999999;

    GameProgress::GetInstance().GetData().m_Money = std::clamp(Call.GetInt(0), 0, kMost);
}

/** @brief 0x1406FFF90 (read). */
static void KeepFromHitsAtBlocks(ScriptCall& Call) { snow::StateActionBoxMove::SetKeepsFromHits(Call.GetInt(0) > 0); }

/** @brief So many levels more, 10 at most. 0x1406E9380 with 0x1403BDF10 (read). */
static void LevelUpAtFishing(ScriptCall& Call)
{
    static constexpr int32_t kLastLevel = 10;

    int32_t& Level = GameProgress::GetInstance().GetData().m_FishingLevel;
    Level = std::min(Level + Call.GetInt(0), kLastLevel);
}

/** @brief 0x1406EE6C0 and 0x1406EE6F0 (read). */
static void ShakePad(ScriptCall& Call) { snow::PadShakes::GetInstance().Play(Call.GetText(0)); }
static void StopPad(ScriptCall&) { snow::PadShakes::GetInstance().StopAll(); }

/** @brief 0x1406FF390 (read). */
static void KeepPadStill(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetKeepsPadStill(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FFE80 (read). */
static void TurnNeckForScript(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetTurnsNeckForScript(Call.GetInt(0) > 0);
    }
}

/** @brief How much of the player is seen, in how many seconds, and whether the book goes along. 0x1406FF3E0 (read). */
static void FadePlayer(ScriptCall& Call)
{
    static constexpr float kCurve = 0.18f; // 0x140ADED30

    const LerpOption Option = LerpOption::InTime(Call.GetFloat(1), kCurve);
    snow::PlayableManager& Players = snow::PlayableManager::GetInstance();

    if (snow::ActorPlayable* const pPlayer = Players.GetPlayer())
    {
        pPlayer->FadeByScript(Call.GetFloat(0), Option);
    }

    if (snow::ActorWhiteBook* const pBook = Call.GetFloat(2) > 0.0f ? Players.GetBook() : nullptr)
    {
        pBook->FadeByScript(Call.GetFloat(0), Option);
    }
}

/** @brief 0x1406F8BD0 (read). */
static void LookDownWithShots(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetLooksDownWithShots(Call.GetInt(0) != 0);
    }
}

static constexpr ScriptCommand kPlayerCommands[] = {
    { "_SetDownAimVulcan", &LookDownWithShots },
    { "_SetPlayerDisablePadShakeCommand", &KeepPadStill },
    { "_SetPlayerNeckRotateInScriptMode", &TurnNeckForScript },
    { "_SetPlayerDitherRate", &FadePlayer },
    { "_PadViveration", &ShakePad },
    { "_PadViverationEnd", &StopPad },
    { "_FishingLevelUp", &LevelUpAtFishing },
    { "_SetPlayerNoDamageInBoxMove", &KeepFromHitsAtBlocks },
    { "_SetInhibitAutoWeaponAttack", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Weapon> },
    { "_SetInhibitAutoMagicAttack", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Magic> },
    { "_SetInhibitAutoGuard", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Guard> },
    { "_SetInhibitAutoAvoid", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Dodge> },
    { "_SetInhibitAutoJump", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Jump> },
    { "_SetInhibitAutoLockOn", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_LockOn> },
    { "_SetInhibitAutoItem", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_Item> },
    { "_SetInhibitAutoBattleAllFlag", &InhibitAutoBattle<ActorPlayable::AutoBattleBit_All> },
    { "_ResetInhibitAutoBattleFlag", &AllowAutoBattle },

    { "_SetPlayerLockOnCheckRangeType", &SetFree<&snow::TargetFinder::SetFreeOfRange> },
    { "_SetPlayerLockOnCheckScreenType", &SetFree<&snow::TargetFinder::SetFreeOfPicture> },
    { "_SetPlayerForceLockOnActor", &LockOnTo },
    { "_IsPlayerLockOnActor", &IsLockedOnTo },

    { "_SetPlayerCollisionRadius", &SetCollisionRadius },
    { "_SetPlayerDirectionToWorld", &TurnToPlace },
    { "_SetPlayerForceStayMotion", &StandAtOnce },
    { "_SetPlayerIgnoreActorPause", &SetIgnoresPause },
    { "_SetPlayerNoDamageLife", &KeepLife },
    { "_SetPlayerSpeed", &SetMotionSpeed },

    { "_GetEquipWeaponItemId", &GetWeaponInHand },
    { "_GetHaveWeaponKindNum", &CountWeapons },
    { "_GetPlayerLevel", &GetLevel },
    { "_SetMoney", &SetMoney },
};

std::span<const ScriptCommand> GetPlayerCommands(void) noexcept
{
    return kPlayerCommands;
}
