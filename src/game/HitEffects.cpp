#include "game/HitEffects.h"

#include <algorithm>
#include <utility>

#include "game/CActorModelBase.h"
#include "game/CameraShaker.h"
#include "game/DamageInfo.h"
#include "game/FightCommands.h"
#include "game/GameRandom.h"
#include "game/PadShakes.h"
#include "game/PlaceMath.h"
#include "game/PlayerSpec.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

using command::DamageHitSpec;
using command::HitEffect;

static bool HasText(const char* Text) noexcept { return Text != nullptr && *Text != '\0'; }

CVector HitEffects::FindPoint(const CVector& Center, float Radius, const DamageInfo& Hit, const CVector& Push) noexcept
{
    static constexpr float kMiddle = 0.5f;
    static constexpr float kFarthest = 2.0f;

    const CVector Way = Hit.m_Point - Center;
    const float Distance = tp::K_MATH::GetLength(Way);

    if (Radius > Distance)
    {
        return Center + (Distance > 0.0f ? Way * (1.0f / Distance) : Push * -1.0f) * Radius;
    }

    return Center + Way * (Hit.m_Size > 0.0f ? std::min(Distance / (2.0f * Hit.m_Size), kFarthest) * kMiddle : kMiddle);
}

/** @brief Values, and by chance up to so much more or less of each. */
static CVector Draw(const float (&Values)[3], const float (&Spreads)[3]) noexcept
{
    const auto Draw = [&](size_t Axis) { return Values[Axis] + GameRandom::GetFloat(-Spreads[Axis], Spreads[Axis]); };

    return { Draw(0), Draw(1), Draw(2) };
}

/** @brief 0x1406A3E50 (read). @param Place looks to whoever has struck */
static void Start(CActorModelBase& Attacker, const HitEffect& Which, const CMatrix& Place, const HitRates* pRates)
{
    if (!HasText(Which.m_Look.m_Name.Get()))
    {
        return;
    }

    CMatrix Turned = Which.m_bByAttacker != 0 ? Attacker.GetMatrix() : Place;
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, Place.GetColumn(tp::K_MATH::kTranslationColumn));

    const CVector Point = tp::K_MATH::Transform(Turned, Draw(Which.m_Offset, Which.m_OffsetSpread));
    const CVector Angles = Draw(Which.m_Angles, Which.m_AngleSpread);
    Turned = Turned * tp::K_MATH::MakeRotationZ(Angles.m_Z) * tp::K_MATH::MakeRotationY(Angles.m_Y) *
             tp::K_MATH::MakeRotationX(Angles.m_X);
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, Point);

    const auto Handle = Attacker.GetEffects().StartAt(Which.m_Look, Turned);
    tp::effect_lib::CEffect* const pEffect = pRates != nullptr ? SnowEffectMan::GetInstance().Find(Handle) : nullptr;

    if (pEffect == nullptr)
    {
        return;
    }

    // Retail multiplies twice, by one line of its code and by another.
    const float Size = pRates->m_EffectSize * pRates->m_EffectSize;
    const auto& Own = Which.m_Look.m_Size;
    pEffect->SetScale({ Own[0] * Size, Own[1] * Size, Own[2] * Size, 1.0f });

    if (pRates->m_EffectSpeed != 1.0f)
    {
        pEffect->SetSpeed(pRates->m_EffectSpeed);
    }
}

void HitEffects::Show(CActorModelBase& Attacker, const CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    static constexpr int32_t kMagic = 3;
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

    const DamageHitSpec* const pSpec = Hit.m_pSpec;

    if (pSpec == nullptr || !Result.Has(DamageResult_Life))
    {
        return;
    }

    const HitRates* const pRates = Hit.m_pRates;
    const char* const pOther = pRates != nullptr ? pRates->m_Shake.Get() : nullptr;

    if (const char* const pShake = HasText(pOther) ? pOther : pSpec->m_Shake.Get(); HasText(pShake))
    {
        camera_shaker::GetInstance().ShakeByName(pShake, ShakeLayer::Hit);
    }

    // 0x1406A6FE0 (read). Not built: that only blows of the player's reach their pad when others have the same specs.
    if (Attacker.GetKind() == CActor::Kind_Player)
    {
        const char* const pOtherPad = pRates != nullptr ? pRates->m_Pad.Get() : nullptr;
        snow::PadShakes::GetInstance().Play(HasText(pOtherPad) ? pOtherPad : pSpec->m_Pad.Get());
    }

    if (Hit.m_Kind != kMagic && Result.Has(DamageResult_GuardHeld | DamageResult_GuardEmpty))
    {
        return;
    }

    const bool HasBall = Result.m_Ball >= 0 && Result.m_Ball < Target.GetHitBallCount();
    const CVector Center = HasBall ? Target.GetHitBallCenter(Result.m_Ball) : Target.GetWaist();
    const float Radius = HasBall ? Target.GetHitBallRadius(Result.m_Ball) : 0.0f;
    const CVector Push = Hit.GetPush(Target);
    const CVector Point = Result.HasMetBody() ? Result.m_Touch.m_Point : FindPoint(Center, Radius, Hit, Push);
    const CMatrix Place = LookAlong(Push * -1.0f, kUp, Point);

    Start(Attacker, pSpec->m_AnyEffect, Place, pRates);
    Start(Attacker, Target.IsHard() ? pSpec->m_HardEffect : pSpec->m_SoftEffect, Place, pRates);

    for (const char* const pSound : { pSpec->m_AnySound.Get(), (Target.IsHard() ? pSpec->m_HardSound : pSpec->m_SoftSound).Get() })
    {
        if (HasText(pSound))
        {
            Attacker.PlaySe(pSound);
        }
    }
}

} // namespace snow
