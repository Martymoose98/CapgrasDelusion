/** @brief What a hit does to the player: the part of snow::ActorPlayable that has to do with it. */
#include <algorithm>
#include <memory>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/DamageInfo.h"
#include "game/ParameterSet.h"
#include "game/PlayerSpec.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"
#include "game/StateActionDamage.h"
#include "game/WeaponMan.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

const DamageSpec::HitBall* ActorPlayable::FindHitBall(int32_t Ball) const noexcept
{
    const DamageSpec::HitBall* const pBalls = m_pDamageSpec != nullptr ? m_pDamageSpec->m_Balls.Get() : nullptr;

    return pBalls != nullptr && Ball >= 0 && Ball < m_pDamageSpec->m_BallCount ? &pBalls[Ball] : nullptr;
}

int32_t ActorPlayable::GetHitBallCount(void) const noexcept
{
    const int32_t Count = CActorBodyBase::GetHitBallCount();

    return Count > 0 && FindHitBall(0) != nullptr ? m_pDamageSpec->m_BallCount : Count;
}

float ActorPlayable::GetHitBallRadius(int32_t Ball) const noexcept
{
    const DamageSpec::HitBall* const pBall = FindHitBall(Ball);

    return pBall != nullptr ? pBall->m_Radius : GetRadius();
}

CVector ActorPlayable::GetHitBallCenter(int32_t Ball) const noexcept
{
    const DamageSpec::HitBall* const pBall = FindHitBall(Ball);
    const int32_t Bone = pBall != nullptr && pBall->m_Bone.Get() != nullptr ? FindBone(pBall->m_Bone.Get()) : -1;

    if (Bone < 0)
    {
        return GetWaist();
    }

    return tp::K_MATH::Transform(GetBonePlace(Bone), { pBall->m_Offset[0], pBall->m_Offset[1], pBall->m_Offset[2] });
}

/** @brief How the body answers, by the flags of the hit. In 0x1406C7B90 (read). */
Reeling ActorPlayable::ChooseReeling(DamageInfo& Hit, uint32_t& Answers) const noexcept
{
    // The script's next hit throws the player over, whatever it is.
    if (m_bIsThrownByNextHit)
    {
        Hit.m_Flags |= DamageFlag_Throws;
        Answers |= HitAnswer_IsThrown;

        return Reeling::Thrown;
    }

    if (Hit.Has(DamageFlag_Unknown2000000))
    {
        return Reeling::None;
    }

    if (Hit.Has(DamageFlag_Throws))
    {
        return Reeling::Thrown;
    }

    if (Hit.Has(DamageFlag_ThrowsFar))
    {
        return Reeling::ThrownFar;
    }

    if (Hit.Has(DamageFlag_Heavy))
    {
        if (!IsInAir())
        {
            return Reeling::Heavy;
        }

        Hit.m_Flags |= DamageFlag_Throws;

        return Reeling::Thrown;
    }

    return Hit.Has(DamageFlag_Middle) ? Reeling::Middle : Reeling::Light;
}

static bool IsAllowed(Reeling Which, uint32_t Answers) noexcept
{
    switch (Which)
    {
    case Reeling::None:
        return false;

    case Reeling::Light:
        return (Answers & HitAnswer_ReelsLight) != 0;

    case Reeling::Middle:
        return (Answers & HitAnswer_ReelsMiddle) != 0;

    case Reeling::Heavy:
        return (Answers & HitAnswer_ReelsHeavy) != 0;

    case Reeling::Thrown:
    case Reeling::ThrownFar:
        return (Answers & HitAnswer_IsThrown) != 0;

    default:
        return true;
    }
}

void ActorPlayable::Bleed(void)
{
    static constexpr uint32_t kBlood = 202;

    CMatrix Place = GetMatrix();
    Place.SetColumn(tp::K_MATH::kTranslationColumn, GetWaist());
    SnowEffectMan::GetInstance().CreateByNumber(kBlood, Place);
    capgras::NotBuilt(0x1406B7820, "stains of blood on the ground");
}

void ActorPlayable::PushByHit(const DamageInfo& Hit)
{
    static constexpr float kSpeed = 0.18f; // 0x140ADED30, metres in a thirtieth of a second
    static constexpr float kFades = 0.08f; // 0x140AE4F38
    static constexpr int32_t kGroup = -1;
    static constexpr int32_t kHeaviest = 100;
    static constexpr int32_t kNotMovedAt = 110;
    static constexpr float kPercent = 100.0f;
    static constexpr float kLeast = 0.25f;

    if (Hit.m_Bonus <= 0.0f)
    {
        return;
    }

    // A heavy weapon holds the player in place.
    const WeaponStrength* const pWeapon = WeaponMan::GetInstance().FindChosenStrength();
    const int32_t Weight = std::min(pWeapon != nullptr ? pWeapon->m_Weight : 0, kHeaviest);
    const float Share = std::clamp(static_cast<float>(kNotMovedAt - Weight) / kPercent, kLeast, 1.0f);
    RemovePushes(kGroup);
    Push(Hit.GetPush(*this) * (Share * kSpeed * Hit.m_Bonus), kFades, kGroup);
}

bool ActorPlayable::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    using Param::ParameterSetAccessor;

    static constexpr int32_t kHurtMessages[] = { 213, 470 }; // for the map's script

    const CActor* const pAttacker = Find(Hit.m_Attacker);

    if (pAttacker == nullptr)
    {
        return false;
    }

    if (!IsAlive())
    {
        return CActorBodyBase::TakeHit(Hit, Result, Ball);
    }

    if (Hit.Has(DamageFlag_Unknown1000000))
    {
        CActorBodyBase::TakeHit(Hit, Result, Ball);

        return true;
    }

    uint32_t Answers = GetHitStatus().Get();

    if ((Answers & HitAnswer_IsHit) == 0 && !Hit.Has(DamageFlag_HitsAlways))
    {
        Result.m_Flags = DamageResult_Invulnerable | DamageResult_NoStrength | DamageResult_None;

        return false;
    }

    m_Targets.Remember(*pAttacker, TargetFinder::Reason::Attacker);
    capgras::NotBuilt(0x1406B2620, "the player's guard, and one that comes just in time");

    const Reeling Asked = ChooseReeling(Hit, Answers);
    Reeling Which = Asked;
    Answers = Hit.Has(DamageFlag_HitsAlways) ? Answers | HitAnswer_All : Answers;

    ParameterSetAccessor* const pNumbers = GetParameters();
    const bool KeepsLife = pNumbers != nullptr && pNumbers->Is(ParameterSetAccessor::Flag_KeepsLife);
    const bool KeepsGuard = pNumbers != nullptr && pNumbers->Is(ParameterSetAccessor::Flag_KeepsGuard);

    if (pNumbers != nullptr)
    {
        pNumbers->SetFlag(ParameterSetAccessor::Flag_KeepsLife, KeepsLife || (Answers & HitAnswer_LosesLife) == 0);
        pNumbers->SetFlag(ParameterSetAccessor::Flag_KeepsGuard, KeepsGuard || (Answers & HitAnswer_LosesGuard) == 0);
    }

    // It counts as one that hurts from the beginning; only a guard takes that back.
    Result.m_Flags |= DamageResult_Life;
    const bool HasMet = CActorBodyBase::TakeHit(Hit, Result, Ball);

    if (pNumbers != nullptr)
    {
        pNumbers->SetFlag(ParameterSetAccessor::Flag_KeepsLife, KeepsLife);
        pNumbers->SetFlag(ParameterSetAccessor::Flag_KeepsGuard, KeepsGuard);
    }

    if (!HasMet)
    {
        return false;
    }

    if (Result.Has(DamageResult_GuardHeld))
    {
        Result.m_Flags &= ~DamageResult_Life;
        Which = Reeling::GuardHeld;
        Answers &= ~HitAnswer_Bleeds;
    }
    else if (Result.Has(DamageResult_GuardEmpty))
    {
        Which = Result.Has(DamageResult_GuardThrough) ? Reeling::ThrownFar : Reeling::GuardBroken;
        Answers = (Answers | (Result.Has(DamageResult_GuardThrough) ? HitAnswer_IsThrown : 0u)) & ~HitAnswer_Bleeds;
    }

    if ((Answers & HitAnswer_Bleeds) != 0)
    {
        Bleed();
    }

    if ((Answers & HitAnswer_IsPushed) != 0)
    {
        PushByHit(Hit);
    }

    capgras::NotBuilt(0x1406A89D0, "actions of the player that shake the camera in their own way when a hit meets them");

    const bool IsDeadly = Result.Has(DamageResult_Dead);
    Which = IsDeadly && Which == Reeling::None ? Reeling::Dead : Which;

    if (Which != Reeling::None && (IsDeadly || IsAllowed(Which, Answers)))
    {
        Blow What;
        What.m_Reeling = Which;
        What.m_Flags = Hit.m_Flags;
        What.m_ThrowForce = Hit.m_ThrowForce;
        What.m_bGuardEmpty = Result.Has(DamageResult_GuardEmpty);
        What.m_Push = Hit.GetPush(*this);
        What.m_Attacker = Hit.m_Attacker;
        m_bIsThrownByNextHit = m_bIsThrownByNextHit && Which != Reeling::Thrown && Which != Reeling::ThrownFar;

        // At once, not at the end of the frame.
        RequestState(std::make_unique<StateActionDamage>(*this, What));
        ChangeState();
    }

    if (IsDeadly || !Result.Has(DamageResult_Life))
    {
        return true;
    }

    // Only after the electric ones comes a time without hits. After the others the reeling itself keeps them away: HitAnswer.
    if (Hit.IsElectric() && m_pDamageSpec != nullptr)
    {
        static constexpr float kWithoutGuard = 0.1f; // 0x140D4F044

        SetUnhittableTime(m_pDamageSpec->m_UnhittableTime * (Result.Has(DamageResult_GuardEmpty) ? kWithoutGuard : 1.0f));
    }

    for (const int32_t Message : kHurtMessages)
    {
        ScriptCallbacks::GetInstance().AnnounceMessage(Message);
    }

    return true;
}

} // namespace snow
