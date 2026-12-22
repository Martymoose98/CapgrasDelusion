#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/CActorVehicle.h"
#include "game/CPlayerParam.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"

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

static constexpr ScriptCommand kFightCommands[] = {
    { "_SetPlayerForceNextDamageTumble", &SetPlayerForceNextDamageTumble },
    { "_SetPlayerMpFullMode", &SetPlayerMpFullMode },
    { "_SetUniqueActorLevel", &SetUniqueActorLevel },
};

std::span<const ScriptCommand> GetFightCommands(void) noexcept
{
    return kFightCommands;
}
