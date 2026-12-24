#include "game/ActorBlackHand.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "capgras/Log.h"
#include "game/ActorWhiteBook.h"
#include "game/CPlayerParam.h"
#include "game/CameraShaker.h"
#include "game/CollisionWorld.h"
#include "game/HitStop.h"
#include "game/PadShakes.h"
#include "game/PlaceMath.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::kTranslationColumn;

namespace snow
{

static constexpr float kBlendFrames = 8.0f;
static constexpr float kSecondsPerFrame = 1.0f / 60.0f;

void MaterialFader::Begin(const tp::fnd::RelPtr<MaterialFade>& Fades, int32_t Count) noexcept
{
    *this = {};
    m_pFades = Fades.Get();
    m_Count = m_pFades != nullptr ? Count : 0;
}

void MaterialFader::Go(float Goal, float Frames) noexcept
{
    m_From = m_Goal;
    m_Goal = Goal;
    m_Seconds = Frames * kSecondsPerFrame;
    m_Time = 0.0f;
}

float MaterialFader::GetShare(void) const noexcept
{
    return m_Seconds > 0.0f && m_Time < m_Seconds ? m_From + (m_Goal - m_From) * std::max(m_Time / m_Seconds, 0.0f) : m_Goal;
}

void MaterialFader::Apply(tp::gx::SceneMesh& Mesh) const
{
    const float Share = GetShare();

    for (int32_t Index = 0; Index < m_Count; ++Index)
    {
        const MaterialFade& Fade = m_pFades[Index];
        const tp::fnd::RelPtr<MaterialFade::Value>* const pValues = Fade.m_Values.Get();

        for (int32_t Number = 0; pValues != nullptr && Number < Fade.m_Count; ++Number)
        {
            const MaterialFade::Value* const pValue = pValues[Number].Get();

            if (pValue == nullptr)
            {
                continue;
            }

            if (pValue->m_Kind == MaterialFade::Kind::Threshold)
            {
                const float Threshold = (pValue->m_Values[0] - 1.0f) * Share + 1.0f;
                Mesh.SetMaterialValue("gAlphaThreshold", { &Threshold, 1 }, Fade.m_Material.Get());
            }
            else if (pValue->m_Kind == MaterialFade::Kind::Color)
            {
                const float OfColor = pValue->m_bOnlyAlpha != 0 ? 1.0f : Share;
                const float Color[] = { pValue->m_Values[0] * OfColor, pValue->m_Values[1] * OfColor, pValue->m_Values[2] * OfColor,
                                        pValue->m_Values[3] * Share };
                Mesh.SetMaterialValue("gColorScale", Color, Fade.m_Material.Get());
            }
        }
    }
}

void ActorBlackHand::Prepare(const CActor& Master, int32_t Index, const BlackHandSpec& Spec)
{
    m_Master = Master.GetHandle();
    m_Index = std::clamp(Index, 0, kMost - 1);
    m_pSpec = &Spec;
    m_Size.m_Value = 1.0f;
    m_Size.m_Goal = 1.0f;
    m_Size.m_Rate = Spec.m_SizeRate;
    m_Fader.Begin(Spec.m_Fades, Spec.m_FadeCount);
    m_Fader.Go(0.0f, 0.0f);
    m_Radius = 0.0f;
    m_HitRadius = 0.0f;
    m_bHasHitBall = false;
    SetShown(false);
}

void ActorBlackHand::SetPhase(Phase Next) noexcept
{
    m_PhaseBefore = m_Phase;
    m_Phase = Next;
    m_bBegins = true;
}

void ActorBlackHand::Join(const command::JoinHands& How) noexcept
{
    m_pJoin = &How;
    SetPhase(Phase::Joins);
}

void ActorBlackHand::Strike(const command::StrikeWithHand& How) noexcept
{
    m_pStrike = &How;
    SetPhase(Phase::Strikes);
}

void ActorBlackHand::ShowJoined(int32_t Count)
{
    if (Count <= 1 || Count > kMost || m_pSpec == nullptr)
    {
        return;
    }

    GetEffects().Start(m_pSpec->m_Join);

    if (m_pSpec->m_JoinStop.m_Seconds > 0.0f)
    {
        HitStop::GetInstance().Start(m_pSpec->m_JoinStop, nullptr);
    }
}

void ActorBlackHand::PlayJoinSound(int32_t Count)
{
    static constexpr const char* kSounds[] = { "se005750_appear_shadow_5", "se005760_combine_shadow_1", "se005770_combine_shadow_2",
                                               "se005780_combine_shadow_3", "se005790_combine_shadow_4" };

    // 5 is allowed as well, but there is no name for it.
    if (Count >= 1 && Count < static_cast<int32_t>(std::size(kSounds)))
    {
        PlaySe(kSounds[Count]);
    }
}

void ActorBlackHand::GrowTo(int32_t Count) noexcept
{
    if (m_pSpec != nullptr && Count >= 0 && Count < BlackHandSpec::kSizes)
    {
        m_Size.m_Goal = m_pSpec->m_Sizes[Count].m_Size;
    }
}

const CActor* ActorBlackHand::GetMaster(void) const noexcept
{
    const CActor* const pMaster = Find(m_Master);

    return pMaster != nullptr ? pMaster : this;
}

uint32_t ActorBlackHand::GetTargets(void) const noexcept
{
    static constexpr uint32_t kOfNobody = Kind_Player | Kind_Companion | Kind_Unknown10; // 22

    const CActor* const pMaster = Find(m_Master);

    return pMaster != nullptr ? pMaster->GetTargets() : kOfNobody;
}

void ActorBlackHand::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    if (CActor* const pMaster = Find(m_Master))
    {
        pMaster->OnOwnHit(Target, Result, Hit);
    }
}

/** @brief The motions of the hands that a charge makes, by their number. 0x1412FDBB0. */
struct HandMotions
{
    const char* m_Appears;
    const char* m_Waits;
    const char* m_Joins; // the first has none
};

static constexpr HandMotions kHands[] = {
    { "_a_charge_st", "_a_charge_lp", "" },           { "_b_charge_st", "_b_charge_lp", "_b_combine" },
    { "_c_charge_st", "_c_charge_lp", "_c_combine" }, { "_d_charge_st", "_d_charge_lp", "_d_combine" },
    { "_e_charge_st", "_e_charge_lp", "_e_combine" },
};

/** @brief And those of its blows. 0x1412FDC28. */
struct StrikeMotions
{
    const char* m_Strikes;
    const char* m_Vanishes;
};

static constexpr StrikeMotions kStrikes[] = {
    { "_a_punch", "_a_punchOff" },           { "_a_chargePunch", "_a_chargePunchOff" },
    { "_a_dashPunch", "_a_dashPunchOff" },   { "_a_dashChargePunch", "_a_dashChargePunchOff" },
    { "_a_upperPunch", "_a_upperPunchOff" }, { "_a_chargeUpperPunch", "_a_chargeUpperPunchOff" },
    { "_a_knockPunch", "_a_knockPunchOff" }, { "_a_chargeKnockPunch", "_a_chargeKnockPunchOff" },
    { "_a_punch", "_a_punchOff" },
};

static size_t GetStrikeIndex(const command::StrikeWithHand* pStrike) noexcept
{
    return pStrike != nullptr ? std::min<size_t>(pStrike->m_Kind, std::size(kStrikes) - 1) : 0;
}

void ActorBlackHand::BeginStrike(void)
{
    static constexpr uint32_t kPlain = 5109;
    static constexpr uint32_t kCharged = 5110;
    static constexpr uint8_t kChargedBit = 1; // of a kind, up to 7

    m_Fader.Go(1.0f, m_bHasAppeared ? 0.0f : m_pSpec->m_StrikeFrames);
    SetShown(true);

    const size_t Kind = GetStrikeIndex(m_pStrike);
    const CVector Here = GetPosition();
    CAudioMan::GetInstance().PlaySe(Kind < 8 && (Kind & kChargedBit) != 0 ? kCharged : kPlain, &Here);
    PlayMotion(kStrikes[Kind].m_Strikes, false, false, 0.0f, 0.0f);
    SetMotionSpeed(m_pStrike->m_Speed);
    m_bHasShaken = false;
    m_bHasShakenPad = false;
    m_Hits.clear();

    const command::HandHit* const pHits = m_pStrike->m_Hits.Get();

    for (int32_t Index = 0; pHits != nullptr && Index < std::min(m_pStrike->m_HitCount, command::StrikeWithHand::kMostHits); ++Index)
    {
        m_Hits.push_back({ &pHits[Index], { pHits[Index].m_Spec, pHits[Index].m_Place } });
    }
}

void ActorBlackHand::BeginPhase(void)
{
    static constexpr const char* kAppearSounds[] = { "se005710_appear_shadow_1", "se005720_appear_shadow_2", "se005730_appear_shadow_3",
                                                     "se005740_appear_shadow_4", "se005750_appear_shadow_5" };

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    switch (m_Phase)
    {
    case Phase::Appears:
        GetEffects().Start(m_pSpec->m_Appear);
        m_Trail = GetEffects().Start(m_pSpec->m_Trail);
        PlaySe(kAppearSounds[m_Index]);
        m_Fader.Go(1.0f, m_pSpec->m_AppearFrames);
        m_bHasAppeared = true;
        PlayMotion(kHands[m_Index].m_Appears, false, false, 0.0f, 0.0f);
        SetShown(true);
        break;

    case Phase::Waits:
        PlayMotion(kHands[m_Index].m_Waits, true, false, kBlendFrames, 0.0f);
        SetShown(true);
        break;

    case Phase::Joins:
        PlayMotion(kHands[m_Index].m_Joins, false, false, kBlendFrames, 0.0f);
        SetMotionSpeed(m_pJoin->m_Speed);
        break;

    case Phase::Strikes:
        BeginStrike();
        break;

    case Phase::Vanishes:
    {
        const BlackHandSpec::Strike& Strike = m_pSpec->m_Strikes[GetStrikeIndex(m_pStrike)];

        m_Hits.clear();
        Effects.Stop(m_Trail, true);
        GetEffects().Start(Strike.m_Vanish);
        m_Fader.Go(0.0f, Strike.m_VanishFrames);
        PlayMotion(kStrikes[GetStrikeIndex(m_pStrike)].m_Vanishes, false, false, kBlendFrames, 0.0f);
        m_Seconds = 0.0f;
        m_SizeBefore = m_Size.m_Value;
        break;
    }

    case Phase::IsCancelled:
        m_Hits.clear();
        Effects.Stop(m_Trail, false);
        Effects.Stop(m_Wave, false);

        if (m_PhaseBefore <= Phase::Waits)
        {
            GetEffects().Start(m_pSpec->m_Cancel);
        }

        m_Seconds = m_pSpec->m_CancelFrames * kSecondsPerFrame;
        m_Fader.Go(0.0f, m_pSpec->m_CancelFrames);
        break;

    default:
        break;
    }
}

void ActorBlackHand::UpdateStrike(void)
{
    const BlackHandSpec::Strike& Strike = m_pSpec->m_Strikes[GetStrikeIndex(m_pStrike)];
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const float Frame = GetMotionFrame();

    if (Effects.IsPlaying(m_Wave))
    {
        if (Strike.m_WaveTo >= 0.0f && Frame >= Strike.m_WaveTo)
        {
            Effects.Stop(m_Wave, false);
            m_Wave = {};
        }
    }
    else if (Frame >= Strike.m_WaveFrom && (Strike.m_WaveTo < 0.0f || Frame < Strike.m_WaveTo))
    {
        m_Wave = GetEffects().Start(Strike.m_Wave);
        Effects.Stop(m_Trail, false);
    }

    if (const char* const pShake = m_pStrike->m_Shake.Get();
        !m_bHasShaken && pShake != nullptr && *pShake != '\0' && IsMotionAt(m_pStrike->m_ShakeFrame))
    {
        m_bHasShaken = true; // retail asks whether the motion passes the frame just now (0x14062EBA0)
        camera_shaker::GetInstance().ShakeByName(pShake, ShakeLayer::Script);
    }

    if (!m_bHasShakenPad && IsMotionAt(m_pStrike->m_PadFrame))
    {
        m_bHasShakenPad = true; // 0x140627E48 (read)
        PadShakes::GetInstance().Play(m_pStrike->m_Pad.Get());
    }
}

void ActorBlackHand::UpdateHits(float Seconds)
{
    static constexpr int32_t kNumber = 5; // of the blows of the hands: DamageInfo::m_Number

    const auto* const pNumbers = dynamic_cast<const CPlayerParam*>(
        PlayableManager::GetInstance().GetPlayer() != nullptr ? PlayableManager::GetInstance().GetPlayer()->GetParameters() : nullptr);

    if (m_Phase != Phase::Strikes || pNumbers == nullptr)
    {
        return;
    }

    AttackStrength Strength;
    Strength.m_Life = pNumbers->GetMagicAttack_maybe();
    Strength.m_Endurance = pNumbers->GetMagicEnduranceAttack();
    Strength.m_Guard = pNumbers->GetMagicGuardAttack();

    const float Frame = GetMotionFrame();
    uint32_t Shared = 0; // all hits of the hand are one blow

    for (Hit& Which : m_Hits)
    {
        const bool HasBegun = Which.m_pSpec->m_From < 0.0f || Frame >= Which.m_pSpec->m_From;
        const bool IsOver = Which.m_pSpec->m_To >= 0.0f && Frame >= Which.m_pSpec->m_To;

        if (!HasBegun || IsOver)
        {
            continue;
        }

        Which.m_Object.Update(*this, Strength, Shared, Seconds, kNumber);
        Shared = Which.m_Object.GetBlow();
    }
}

bool ActorBlackHand::UpdatePhase(float Seconds)
{
    if (std::exchange(m_bBegins, false))
    {
        BeginPhase();
    }

    switch (m_Phase)
    {
    case Phase::Appears:
        if (HasMotionEnded())
        {
            SetPhase(Phase::Waits);
        }

        return true;

    case Phase::Joins:
        return !HasMotionEnded();

    case Phase::Strikes:
        if (HasMotionEnded())
        {
            SetPhase(Phase::Vanishes);
        }
        else
        {
            UpdateStrike();
        }

        return true;

    case Phase::Vanishes:
        m_Seconds += Seconds;

        if (const float Whole = m_pSpec->m_ShrinkSeconds; Whole > 0.0f)
        {
            m_Size.m_Value = m_SizeBefore + (1.0f - m_SizeBefore) * std::clamp(m_Seconds / Whole, 0.0f, 1.0f);
            m_Size.m_Goal = m_Size.m_Value;
        }

        return !HasMotionEnded();

    case Phase::IsCancelled:
        m_Seconds -= Seconds;

        return m_Seconds > 0.0f;

    default:
        return true;
    }
}

bool ActorBlackHand::ExecuteFourth(float Seconds)
{
    if (m_pSpec == nullptr || !UpdatePhase(Seconds))
    {
        GetEffects().StopAll();

        return false;
    }

    m_Size.Step(Seconds * kFramesPerSecond);
    m_Fader.Update(Seconds);
    UpdateHits(Seconds);

    return true;
}

void ActorBlackHand::UpdateSmoke(void)
{
    static constexpr const char* kArm[] = { "arm_Bone01", "arm_Bone03", "arm_Bone04", "hand_Bone02" };
    static constexpr float kHandRadii[] = { 0.7f, 0.6f, 0.55f, 0.5f, 0.4f }; // 0x140C79888
    static constexpr uint32_t kSolid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::Box);
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
    static constexpr CVector kAhead = { 0.0f, 0.0f, 1.0f };

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    const auto Show = [&Effects](tp::effect_lib::CEffectHandle& Which, const CollisionHit& Hit, const CVector& Along)
    {
        if (!Hit.m_bHit)
        {
            Effects.Stop(Which, false);
            Which = {};

            return;
        }

        const CMatrix Place = LookAlong(tp::K_MATH::HasLength(Along) ? tp::K_MATH::Normalize(Along) : kAhead, kUp, Hit.m_Point);

        if (tp::effect_lib::CEffect* const pKnown = Effects.Find(Which))
        {
            pKnown->SetTransform(Place);
        }
        else
        {
            Which = Effects.Create("efP_blackHandMoya01", Place);
        }
    };

    if (m_Phase > Phase::Joins)
    {
        Show(m_Smoke[0], {}, {});
        Show(m_Smoke[1], {}, {});

        return;
    }

    const auto GetPlace = [this](size_t Index) { return GetBonePlace(FindBone(kArm[Index])); };
    CVector From = GetPlace(0).GetColumn(kTranslationColumn);
    CVector Along;
    CollisionHit Through;

    for (size_t Index = 1; Index < std::size(kArm) && !Through.m_bHit; ++Index)
    {
        const CVector To = GetPlace(Index).GetColumn(kTranslationColumn);
        Through = CollisionWorld::GetInstance().CheckLine(From, To, kSolid);
        Along = To - From;
        From = To;
    }

    const CMatrix Hand = GetPlace(std::size(kArm) - 1);
    Show(m_Smoke[0], Through, Along);
    Show(m_Smoke[1], CollisionWorld::GetInstance().CheckSphere(Hand.GetColumn(kTranslationColumn), kHandRadii[m_Index], kSolid),
         Hand.GetColumn(tp::K_MATH::kLeftColumn));
}

void ActorBlackHand::UpdateModel(float Seconds)
{
    if (const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook(); pBook != nullptr && m_bFollowsBook)
    {
        SetMatrix(pBook->GetMatrix());
    }

    SetModelScale({ m_Size.m_Value, m_Size.m_Value, m_Size.m_Value });
    ActorSnowModel::UpdateModel(Seconds);

    if (GetMesh() != nullptr)
    {
        m_Fader.Apply(*GetMesh());
    }

    UpdateSmoke();
}

} // namespace snow
