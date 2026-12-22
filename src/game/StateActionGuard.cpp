#include "game/StateActionGuard.h"

#include "capgras/Log.h"
#include "game/ActorActionBody.h"
#include "game/ActorPlayable.h"
#include "game/DamageInfo.h"
#include "game/HitStop.h"
#include "game/PlayerSpec.h"
#include "game/ScriptCallbacks.h"

namespace snow
{

static constexpr char kGuardName[] = "guard"; // 0x1412FC928
static constexpr char kStandName[] = "stay_guard";

StateActionGuard::StateActionGuard(ActorActionBody& Actor, bool IsPressed, bool GoesOn)
    : StateActionSequential(Actor, kGuardName), m_bIsPressed(IsPressed)
{
    SetBeginsInMiddle(GoesOn);
    SetHasActionsInAir(true);
}

bool StateActionGuard::Stands(void) const noexcept
{
    const ActionStateController& Controller = m_Actor.GetController();

    return Controller.m_Mode == MoveMode::Stand || (m_Actor.GetAirTime() > 0.0f && Controller.m_JumpedFrom == MoveKind::None);
}

void StateActionGuard::OnStart(void)
{
    static constexpr int32_t kMessage = 228; // for the map's script
    static constexpr const char* kOutOfDodge[] = { "dodge_f_guard", "dodge_b_guard", "dodge_l_guard", "dodge_r_guard" };

    ActionStateController& Controller = m_Actor.GetController();
    const MoveMode Before = Controller.m_Mode;
    const bool HasDashed = Controller.m_bDashes;
    const bool Stood = Stands();

    TakeBody();
    m_Actor.SetWeaponInHand(true);
    Controller.m_bGuardWasHeld = !m_bIsPressed;
    Controller.StopDash();
    Controller.m_JumpedFrom = MoveKind::Unknown;

    if (Controller.m_DodgedTo < ActionStateController::kNoSide)
    {
        SetName(kOutOfDodge[Controller.m_DodgedTo]);
    }
    else if (HasDashed)
    {
        SetName("dash_guard");
    }
    else if (Stood)
    {
        SetName(kStandName);
    }

    StateActionSequential::OnStart();

    // What braking and landing were about goes on.
    if (Before == MoveMode::Brake || Before == MoveMode::Land)
    {
        Controller.m_MayBeCut |= static_cast<uint16_t>(1u << static_cast<uint32_t>(Before));
    }

    ScriptCallbacks::GetInstance().AnnounceMessage(kMessage);
}

void StateActionGuard::StartPart(Part Next)
{
    if (Next != Part::Begin)
    {
        SetName(Next == Part::End && Stands() ? kStandName : kGuardName);
    }

    StateActionSequential::StartPart(Next);
}

bool StateActionGuard::Update(float Seconds)
{
    m_Walk.Update(m_Actor, Seconds);

    if (GetPart() != Part::End && !m_Actor.CanGuard())
    {
        StartPart(Part::End);
    }

    return StateActionSequential::Update(Seconds);
}

StateActionJustGuard::StateActionJustGuard(ActorActionBody& Actor, const CActor::Handle& Attacker, uint32_t HitFlags)
    : StateActionSequential(Actor, "just_guard"), m_Attacker(Attacker), m_HitFlags(HitFlags)
{
    SetHasActionsInAir(true);
}

void StateActionJustGuard::OnStart(void)
{
    static constexpr int32_t kMessage = 495; // for the map's script

    TakeBody();

    if (const CActor* const pAttacker = CActor::Find(m_Attacker))
    {
        m_Actor.AimAtGuarded(pAttacker);
        ScriptCallbacks::GetInstance().AnnounceMessage(kMessage);
    }

    StateActionSequential::OnStart();
}

void StateActionJustGuard::OnEnd(void)
{
    HitStop::GetInstance().Clear();
    m_Actor.AimAtGuarded(nullptr);
}

bool StateActionJustGuard::Update(float Seconds)
{
    // The one who was guarded against stays the target until the time for a blow back is over.
    const ActionCancel& Cancel = m_Actor.GetController().m_Cancel;
    bool MayStrike = Cancel.AllowsPressed(Wish::Light) || Cancel.AllowsPressed(Wish::Heavy);

    for (int32_t Magic = static_cast<int32_t>(Wish::FirstMagic); Magic < static_cast<int32_t>(Wish::LastMagic); ++Magic)
    {
        MayStrike = MayStrike || Cancel.AllowsPressed(static_cast<Wish>(Magic));
    }

    if (m_bMayStrike && !MayStrike)
    {
        m_Actor.AimAtGuarded(nullptr);
    }

    m_bMayStrike = MayStrike;

    return StateActionSequential::Update(Seconds);
}

void StateActionJustGuard::HandleFlag(uint8_t Flag)
{
    if (Flag == command::RaiseFlag::Flag_PushesAttacker)
    {
        capgras::NotBuilt(0x1400DBCC0, "that a guard at the right moment pushes the attacker back");

        return;
    }

    const auto* const pPlayer = dynamic_cast<const ActorPlayable*>(&m_Actor);
    const DamageSpec* const pSpec = pPlayer != nullptr ? pPlayer->GetDamageSpec() : nullptr;

    if (pSpec != nullptr)
    {
        const size_t Strength = (m_HitFlags & DamageFlag_Heavy) != 0 ? 2 : (m_HitFlags & DamageFlag_Middle) != 0 ? 1 : 0;
        HitStop::GetInstance().Start(pSpec->m_InTimeStops[Strength], nullptr);
    }
}

} // namespace snow
