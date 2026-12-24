#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/ActorKinds.h"
#include "game/BattleStatus.h"
#include "game/BulletMan.h"
#include "game/CActorVehicle.h"
#include "game/CPlayerParam.h"
#include "game/DropItems.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"

/** @brief Commands about fighting. */

/** @brief 0x140702F00 (read), for the player. An enemy's numbers do not know yet how to change their level. */
static void SetUniqueActorLevel(ScriptCall& Call)
{
    const CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));

    if (pActor == nullptr)
    {
        return;
    }

    if ((pActor->GetKind() & CActor::Kind_Player) == 0)
    {
        capgras::NotBuilt(0x140702F00, "another level for somebody who is not the player");

        return;
    }

    CPlayerParam& Numbers = CPlayerParam::Get(0);
    Numbers.SetLevel(Call.GetInt(1), true, true);
    capgras::Log("the player: level %d, life %d of %d, attack %d", Numbers.GetLevel() + 1, Numbers.GetLife(), Numbers.GetMaxLife(),
                 Numbers.GetAttack());
}

/** @brief 0x1406FFE40 (read). */
static void SetPlayerMpFullMode(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetMagicStaysFull(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FF670 (read). */
static void SetPlayerForceNextDamageTumble(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetThrownByNextHit(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FFDE0 (read). */
static void SetPlayerMpFull(ScriptCall& /*Call*/)
{
    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        if (auto* const pNumbers = dynamic_cast<CPlayerParam*>(pPlayer->GetParameters()))
        {
            pNumbers->SetMagic(pNumbers->GetMaxMagic());
        }
    }
}

/** @brief 0x1406E7C40 and, with a level, 0x1406E7C80 (read). */
static void CreateLvUpEffect(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->ShowLevelUp(Call.m_Arguments.m_Count > 0 ? std::optional(Call.GetInt(0)) : std::nullopt);
    }
}

/** @brief The name of a model and a function: for all of the model's class. 0x1406E41F0 (read). */
static void AddKillEnemyCallback(ScriptCall& Call)
{
    const ActorKind* const pKind = FindActorKind(Call.GetText(0));

    if (pKind == nullptr)
    {
        capgras::NotBuilt(0x1406E41F0, "who waits for the death of an actor whose class is not built");

        return;
    }

    ScriptCallbacks::GetInstance().AddKillCallback(static_cast<int32_t>(pKind->m_Class), Call.GetText(1));
}

/** @brief 0x1406F17D0 (read). */
static void RemoveKillEnemyCallback(ScriptCall& Call)
{
    if (const ActorKind* const pKind = FindActorKind(Call.GetText(0)))
    {
        ScriptCallbacks::GetInstance().RemoveKillCallback(static_cast<int32_t>(pKind->m_Class));
    }
}

/** @brief 0x1406F1600 and 0x1406F1610 (read). That a script's own bullets have a number, by which the second leaves them, is not built. */
static void RemoveBullets(ScriptCall&) { BulletMan::GetInstance().Clear(); }
static void EndBullets(ScriptCall&) { BulletMan::GetInstance().EndAll(); }

static void HoldBattleStatus(ScriptCall& Call) { snow::BattleStatus::GetInstance().SetHeld(Call.GetInt(0) != 0); }

/** @brief All that lies on the ground goes. 0x1406E8800 (read), where the number says whether its glow goes at once. */
static void RemoveDrops(ScriptCall&) { DropItems::GetInstance().Clear(); }

static constexpr ScriptCommand kFightCommands[] = {
    { "_DropItemRemoveAll", &RemoveDrops },
    { "_RemoveAllBullet", &RemoveBullets },
    { "_RemoveAllBulletWithoutScriptId", &EndBullets },
    { "_SetPauseBattleStatusUpdate", &HoldBattleStatus },
    { "_AddKillEnemyCallback", &AddKillEnemyCallback },
    { "_RemoveKillEnemyCallback", &RemoveKillEnemyCallback },
    { "_CreateLvUpEffect", &CreateLvUpEffect },
    { "_CreateLvUpEffectWithLevel", &CreateLvUpEffect },
    { "_SetPlayerForceNextDamageTumble", &SetPlayerForceNextDamageTumble },
    { "_SetPlayerMpFull", &SetPlayerMpFull },
    { "_SetPlayerMpFullMode", &SetPlayerMpFullMode },
    { "_SetUniqueActorLevel", &SetUniqueActorLevel },
};

std::span<const ScriptCommand> GetFightCommands(void) noexcept
{
    return kFightCommands;
}
