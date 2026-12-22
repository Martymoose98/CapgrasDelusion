/** @brief What a hit does to the player: the part of snow::ActorPlayable that has to do with it. */
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/DamageInfo.h"
#include "game/HitBlood.h"
#include "game/ParameterSet.h"
#include "game/PlayerSpec.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"
#include "game/StateActionDamage.h"
#include "game/StateActionGuard.h"
#include "game/StateActionLadder.h"
#include "game/SystemSettings.h"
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

/** @brief Whether a way points to where the body looks, or no more than half of a width beside it. In 0x140670F30 (read). */
bool ActorPlayable::IsInFront(const CVector& Way, float Width) const noexcept
{
    const float Angle = CCamera::GetYawOf(Way) - CCamera::GetYawOf(GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));

    return std::hypot(Way.m_X, Way.m_Z) > 0.0f &&
           std::fabs(std::remainder(Angle, 2.0f * std::numbers::pi_v<float>)) <= Width / 2.0f;
}

bool ActorPlayable::IsGuarding(const CVector& Way) const noexcept
{
    return m_pDamageSpec != nullptr && GetController().m_bGuardIsUp && IsInFront(Way, m_pDamageSpec->m_GuardAngle);
}

/**
 * @brief In 0x1406C7B90 with 0x1406B2620 (read). For an attacker straight above retail compares the player's own direction in the world
 * with the angle, so that it depends on where north is; here that is no guard.
 */
bool ActorPlayable::GuardsInTime(const DamageInfo& Hit, const CActor& Attacker) const noexcept
{
    static constexpr int32_t kBlow = 2; // no magic

    const ActionStateController& Controller = GetController();
    const bool IsReady = Controller.m_bGuardsInTime && !Controller.m_bGuardWasHeld && !m_bIsLimited && m_pDamageSpec != nullptr;
    const bool Throws = Hit.Has(DamageFlag_Throws | DamageFlag_ThrowsFar);
    const bool IsToBeGuarded = !Hit.Has(DamageFlag_HitsAlways) && (Hit.Has(DamageFlag_Unknown200) || (Hit.m_Kind == kBlow && !Throws));

    // Not by GetPush: a direction of the hit's own counts without its flag, too.
    const bool HasWay = tp::K_MATH::DotProduct(Hit.m_Direction, Hit.m_Direction) > 0.0f;
    const CVector Back = HasWay ? Hit.m_Direction * -1.0f : Attacker.GetWaist() - GetWaist();

    return IsReady && IsToBeGuarded && IsInFront(Back, m_pDamageSpec->m_InTimeAngle);
}

/** @brief A guard has held: by how strong the blow was, and by how much of the guard is left. In 0x1406C7B90 (read). */
void ActorPlayable::PlayGuardSounds(const DamageInfo& Hit)
{
    enum Strength : size_t
    {
        Strength_Light = 0,
        Strength_Middle = 1,
        Strength_Heavy = 2,
        Strength_Magic = 3,
    };

    static constexpr int32_t kMagic = 3;

    const Param::ParameterSetAccessor* const pNumbers = GetParameters();

    if (m_pCommon == nullptr || pNumbers == nullptr)
    {
        return;
    }

    const Strength Which = Hit.m_Kind == kMagic         ? Strength_Magic
                           : Hit.Has(DamageFlag_Heavy)  ? Strength_Heavy
                           : Hit.Has(DamageFlag_Middle) ? Strength_Middle
                                                        : Strength_Light;

    if (const char* const pName = m_pCommon->m_GuardSounds[Which].Get(); pName != nullptr && *pName != '\0')
    {
        PlaySe(pName);
    }

    const int32_t Full = pNumbers->GetMaxGuard();
    const float Share = Full > 0 ? std::clamp(static_cast<float>(pNumbers->GetGuard()) / static_cast<float>(Full), 0.0f, 1.0f) : 1.0f;
    const PlayerCommonSpec::GuardLeft* const pRows = m_pCommon->m_GuardLeft.Get();
    const PlayerCommonSpec::GuardLeft* pNearest = nullptr;

    for (int32_t Index = 0; pRows != nullptr && Index < m_pCommon->m_GuardLeftCount; ++Index)
    {
        if (pRows[Index].m_Share >= Share && (pNearest == nullptr || pRows[Index].m_Share < pNearest->m_Share))
        {
            pNearest = &pRows[Index];
        }
    }

    if (pNearest != nullptr && pNearest->m_Sound.Get() != nullptr)
    {
        PlaySe(pNearest->m_Sound.Get());
    }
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

void ActorPlayable::Bleed(const DamageInfo& Hit)
{
    static constexpr uint32_t kBlood = 202;
    static constexpr float kStepSeconds = 0.1f; // from one stain to the next

    if (!SystemSettings::GetInstance().HasBlood())
    {
        return;
    }

    CMatrix Place = GetMatrix();
    Place.SetColumn(tp::K_MATH::kTranslationColumn, GetWaist());
    SnowEffectMan::GetInstance().CreateByNumber(kBlood, Place);

    if (!IsInAir() && m_pCommon != nullptr)
    {
        HitBlood::GetInstance().StainRoundFeet(*this, m_pCommon->m_GroundBlood, HitBlood::DrawStainCount(Hit), kStepSeconds);
    }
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
    Reeling Asked = ChooseReeling(Hit, Answers);

    if (auto* const pLadder = dynamic_cast<StateActionLadder*>(GetState()))
    {
        pLadder->OnHit();
        Asked = IsInAir() ? Reeling::Thrown : Asked;
        Answers |= IsInAir() ? HitAnswer_IsThrown : 0u;
    }

    if (GuardsInTime(Hit, *pAttacker))
    {
        // Nothing is lost. Not built: what is seen and heard of it besides its action.
        if (Hit.Has(DamageFlag_Unknown200))
        {
            Result.m_Flags |= DamageResult_InTime;
            Find(Hit.m_Attacker)->HandleMessage({ ActorMessage::kGuardedInTime, this, 0 });
        }

        RequestState(std::make_unique<StateActionJustGuard>(*this, Hit.m_Attacker, Hit.m_Flags));
        ChangeState();

        return true;
    }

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
        PlayGuardSounds(Hit);
        Answers &= ~HitAnswer_Bleeds;
    }
    else if (Result.Has(DamageResult_GuardEmpty))
    {
        Which = Result.Has(DamageResult_GuardThrough) ? Reeling::ThrownFar : Reeling::GuardBroken;
        Answers = (Answers | (Result.Has(DamageResult_GuardThrough) ? HitAnswer_IsThrown : 0u)) & ~HitAnswer_Bleeds;
    }

    if ((Answers & HitAnswer_Bleeds) != 0)
    {
        Bleed(Hit);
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
