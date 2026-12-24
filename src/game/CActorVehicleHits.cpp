/** @brief What a hit does to people and shades: the part of CActorVehicle that has to do with it. */
#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "game/CActorVehicle.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/GameDifficult.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/StateMessages.h"

using tp::K_MATH::CVector;

static constexpr float kDegreesOfTurn = 360.0f;

void CActorVehicle::RaiseHitFlags(const DamageInfo& Hit, const DamageResult& Result) noexcept
{
    const auto Raise = [this](bool Condition, HitFlag Flag) { m_HitFlags |= Condition ? static_cast<uint32_t>(Flag) : 0u; };

    if (Result.Has(DamageResult_Crushed) || Result.Has(DamageResult_LifeKept))
    {
        Raise(true, Result.Has(DamageResult_Crushed) ? HitFlag::Crushed : HitFlag::LifeKept);
    }

    if (Result.Has(DamageResult_GuardHeld))
    {
        Raise(true, HitFlag::GuardHeld);
    }
    else if (Result.Has(DamageResult_GuardEmpty))
    {
        Raise(true, HitFlag::GuardBroken);
    }
    else
    {
        Raise(Result.Has(DamageResult_Staggers), HitFlag::Staggers);
    }

    Raise(Hit.Has(DamageFlag_Throws), HitFlag::Thrown);
    Raise(!Hit.Has(DamageFlag_Throws) && Hit.Has(DamageFlag_ThrowsFar), HitFlag::ThrownFar);
    Raise(Hit.Has(DamageFlag_Heavy), HitFlag::Heavy);
    Raise(!Hit.Has(DamageFlag_Heavy) && Hit.Has(DamageFlag_Middle), HitFlag::Middle);
}

/** @brief A part of the full life, to the nearest whole number. */
static int32_t GetPartOfLife(const CActorBodyBase& Who, float Part) noexcept
{
    static constexpr float kHalf = 0.5f;

    return Who.GetParameters() != nullptr ? static_cast<int32_t>(static_cast<float>(Who.GetParameters()->GetMaxLife()) * Part + kHalf) : 0;
}

int32_t CActorVehicle::GetLifeToFlinch(void) const noexcept
{
    return GetPartOfLife(*this, 0.007f);
}

int32_t CActorVehicle::GetLifeToFall(void) const noexcept
{
    return GetPartOfLife(*this, 0.05f);
}

bool CActorVehicle::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    if (!CActorBodyBase::TakeHit(Hit, Result, Ball))
    {
        return false;
    }

    if (Result.Has(DamageResult_NoStrength))
    {
        return true;
    }

    RaiseHitFlags(Hit, Result);

    // 0x1402AFD00 (read at its caller): whoever strikes it is known to it from then on.
    if (Find(m_Target) == nullptr && Find(Hit.m_Attacker) != nullptr)
    {
        m_Target = Hit.m_Attacker;
    }

    if (!IsAlive())
    {
        StateMessages::GetInstance().Send(StateMessage::kHurt, *this, *this, &Result);
    }
    else if (HasHitFlag(HitFlag::GuardHeld) || HasHitFlag(HitFlag::GuardBroken))
    {
        const int32_t Number = HasHitFlag(HitFlag::GuardHeld) ? StateMessage::kGuardHeld : StateMessage::kGuardBroken;
        StateMessages::GetInstance().Send(Number, *this, *this, &Result);
    }
    else if (Result.Has(DamageResult_Life))
    {
        StateMessages::GetInstance().Send(StateMessage::kHurt, *this, *this, &Result);

        if (HasHitFlag(HitFlag::Staggers))
        {
            StateMessages::GetInstance().Send(StateMessage::kStaggered, *this, *this, &Result);
        }
    }

    return true;
}

void CActorVehicle::SetHabits(const Habits& New, int32_t Variant) noexcept
{
    m_Habits = New;
    m_Variant = Variant;
}

const CActor* CActorVehicle::FindTarget(void)
{
    if (const CActor* const pKnown = Find(m_Target); pKnown != nullptr && pKnown->IsAlive())
    {
        return pKnown;
    }

    m_Target = {};
    const CActor* const pSeen = FindInSight();

    if (pSeen != nullptr)
    {
        SetTarget(*pSeen);
    }

    return pSeen;
}

const CActor* CActorVehicle::FindInSight(float Farther)
{
    const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr || !pPlayer->IsAlive())
    {
        return nullptr;
    }

    const CVector Way = pPlayer->GetPosition() - GetPosition();
    const float Angle = CCamera::GetYawOf(Way) - CCamera::GetYawOf(GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));
    const float HalfSight = m_Habits.m_SightAngle * std::numbers::pi_v<float> / kDegreesOfTurn;
    const bool IsInSight = std::hypot(Way.m_X, Way.m_Z) <= m_Habits.m_SightDistance * Farther &&
                           std::fabs(std::remainder(Angle, 2.0f * std::numbers::pi_v<float>)) <= HalfSight;

    if (!IsInSight)
    {
        return nullptr;
    }

    SetCollisionEnabled(false);
    const bool IsHidden = CollisionWorld::GetInstance().CheckLine(GetWaist(), pPlayer->GetWaist(), ToMask(CollisionGroup::Wall)).m_bHit;
    SetCollisionEnabled(true);

    return IsHidden ? nullptr : pPlayer;
}

bool CActorVehicle::IsNearTarget(void) const noexcept
{
    static constexpr float kNear = 1.5f; // parts of the reach of its blows

    const CActor* const pKnown = Find(m_Target);

    if (pKnown == nullptr)
    {
        return false;
    }

    const CVector Way = pKnown->GetPosition() - GetPosition();

    return std::hypot(Way.m_X, Way.m_Z) <= m_Numbers.GetAttackReach() * kNear;
}

bool CActorVehicle::WantsTo(float Wish) const noexcept
{
    static constexpr float kPercent = 100.0f;

    if (Wish <= 0.0f)
    {
        return false;
    }

    const snow::DifficultParam& Difficulty = snow::GameDifficult::GetInstance().Get();
    const float Rage = IsEnraged() ? kRageFactor : 1.0f;
    const float Chance = (std::max(m_Habits.m_Eagerness, 1.0f) + Wish) * Rage * Difficulty.m_AttackWish;
    const float Dice = GameRandom::GetFloat(0.0f, kPercent);

    return std::max(Chance, Difficulty.m_AttackWishLeast) >= Dice;
}

float CActorVehicle::GetMotionFrame(void)
{
    const tp::mot::MotionPlayer* const pPlayer = GetMotion().IsCreated() ? GetMotion().GetChannel(0)->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetFrame() : 0.0f;
}

void CActorVehicle::Kill(void)
{
    m_Numbers.SetLife(0);
    m_Numbers.SetFlag(Param::ParameterSetAccessor::Flag_Alive, false);
    OnDeath();
}

void CActorVehicle::OnDeath(void)
{
    ScriptActors::GetInstance().Forget(*this);
    m_bHasHitBall = false;
    SetSolid(false);
}

bool CActorVehicle::HasMotionEnded(void)
{
    return !GetMotion().IsCreated() || GetMotion().GetChannel(0)->HasEnded();
}
