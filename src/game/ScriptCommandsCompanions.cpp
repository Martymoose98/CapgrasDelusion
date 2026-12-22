#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/WeaponMan.h"

/** @brief What the scripts do with those who go with the player, and with what the player carries and looks at. */

using snow::ActorPlayable;
using snow::player_neck_controller;

static ActorPlayable* GetPlayer(void) noexcept { return snow::PlayableManager::GetInstance().GetPlayer(); }

// ---- the weapon -------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1407008E0 and 0x140700930 (read), by the number of the item. Retail loads the model only in the second. */
static void SetWeapon(ScriptCall& Call)
{
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Call.GetInt(0));

    if (Weapon < 0)
    {
        return;
    }

    WeaponMan::GetInstance().Choose(Weapon);

    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->OnWeaponChange();
    }
}

/** @brief 0x140706710 (read): the item says which weapon and which level, the second number whether the player takes it. */
static void SetWeaponLevel(ScriptCall& Call)
{
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Call.GetInt(0));
    const int32_t Level = WeaponMan::GetLevelOfItem(Call.GetInt(0));

    if (Weapon < 0 || Level < 0)
    {
        return;
    }

    GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon] = static_cast<int8_t>(Level);

    if (Call.GetInt(1) != 0 && Weapon == WeaponMan::GetChosen())
    {
        WeaponMan::GetInstance().Choose(Weapon);
    }
}

/** @brief 0x140706630 (read): in the hand, or put away. */
static void SetWeaponInHand(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetWeaponInHand(Call.GetInt(0) != 0);
    }
}

/** @brief 0x140706670 (read): the same, but only for somebody in the air. */
static void SetWeaponInHandInAir(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer(); pPlayer != nullptr && pPlayer->IsInAir())
    {
        pPlayer->SetWeaponInHand(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EDB60 (read). */
static void IsWeaponInHand(ScriptCall& Call)
{
    const ActorPlayable* const pPlayer = GetPlayer();
    Call.Answer(pPlayer != nullptr && pPlayer->HasWeaponInHand() ? 1 : 0);
}

/** @brief 0x1407066D0 (read). */
static void ShowWeapon(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetWeaponShown(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EFBB0 (read): whether the actions may draw it and put it away. */
static void SetMayDraw(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetMayDraw(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EAC50 (read). */
static void GetWeapon(ScriptCall& Call) { Call.Answer(WeaponMan::GetChosen()); }

// ---- the head ---------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406FE4A0 (read). */
static void SetNeckActive(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetActive(player_neck_controller::Switch::Script, Call.GetInt(0) > 0, false);
    }
}

/** @brief 0x140700310 (read). */
static void ProhibitNeck(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetProhibitsNeck(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FE5A0 (read): a number, a place, and from how far away. */
static void AddNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->AddPoint(Call.GetInt(0), { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) }, Call.GetFloat(4));
    }
}

/** @brief 0x1406E8DF0 (read). */
static void RemoveNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->RemovePoint(Call.GetInt(0));
    }
}

/** @brief 0x1406E5C10 (read). */
static void ClearNeckPoints(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->ClearPoints();
    }
}

/** @brief 0x1406FE4F0 (read). */
static void ForceNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetForcedPoint(tp::K_MATH::CVector{ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
    }
}

/** @brief 0x1406F3360 (read). */
static void ReleaseNeckPoint(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetForcedPoint(std::nullopt);
    }
}

// ---- the bones that swing ---------------------------------------------------------------------------------------------------------------

/** @brief 0x140703D60 (read): whose they are, and whether they come to rest before they are seen, with those of the weapon. */
static void ResetBones(ScriptCall& Call)
{
    static constexpr int32_t kPlayer = -1; // 0x140419730

    if (Call.GetInt(0) != kPlayer)
    {
        capgras::NotBuilt(0x140703D60, "swinging bones that a script hangs up anew, of others than the player");
        return;
    }

    const bool BeforeSeen = Call.GetInt(1) != 0;

    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetPhysics().RequestReset(BeforeSeen);
    }

    if (BeforeSeen)
    {
        WeaponMan::GetInstance().RequestReset(true);
    }
}

static constexpr ScriptCommand kCompanionCommands[] = {
    { "_GetEquipWeaponId", &GetWeapon },
    { "_IsWeaponAppear", &IsWeaponInHand },
    { "_PlayerWeaponAppearActionEnable", &SetMayDraw },
    { "_SetPlayerWeapon", &SetWeapon },
    { "_SetPlayerWeaponWithLoad", &SetWeapon },
    { "_SetWeaponAppear", &SetWeaponInHand },
    { "_SetWeaponAppearInAir", &SetWeaponInHandInAir },
    { "_SetWeaponDraw", &ShowWeapon },
    { "_SetWeaponLevel", &SetWeaponLevel },

    { "_ClearNeckRotateTargetPoint", &ClearNeckPoints },
    { "_EraseNeckRotateTargetPoint", &RemoveNeckPoint },
    { "_ResetNeckRotateForcePoint", &ReleaseNeckPoint },
    { "_SetNeckRotateActive", &SetNeckActive },
    { "_SetNeckRotateForcePoint", &ForceNeckPoint },
    { "_SetNeckRotateTargetPoint", &AddNeckPoint },
    { "_SetPlayerProhibitNeckControl", &ProhibitNeck },

    { "_SetUniqueActorResetPhysicalBone", &ResetBones },
};

std::span<const ScriptCommand> GetCompanionCommands(void) noexcept { return kCompanionCommands; }
