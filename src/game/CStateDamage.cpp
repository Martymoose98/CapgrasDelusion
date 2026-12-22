#include "game/CStateDamage.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/CaviaRandom.h"
#include "game/DamageInfo.h"
#include "game/GameDifficult.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;

/** @brief The first of retail's numbers that is more urgent than what an actor does by itself. */
static constexpr int32_t kDamagePriority = 4; // 0x1401FA1D0
static constexpr int32_t kDeadPriority = 9;   // 0x1401FA840

static float Draw(float Least, float Most) noexcept
{
    return Least + (Most - Least) * static_cast<float>(GetCaviaRandom()) / static_cast<float>(kHighestCaviaRandom);
}

/** @brief Where a hit came from, seen from who was hit. 0x1400E07A0 (read). */
enum class HitSide : uint8_t
{
    Behind = 1,
    Left = 2,
    Right = 3, // or before it
};

static HitSide FindSide(const CActorVehicle& Who, const CVector& Push) noexcept
{
    static constexpr float kBehind = 0.7f;

    if (tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), Push) > kBehind)
    {
        return HitSide::Behind;
    }

    return tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn), Push) < 0.0f ? HitSide::Left : HitSide::Right;
}

CStateDamage_Human::CStateDamage_Human(const DamageResult& Result, const CActorVehicle& Who)
    : CState(kDamagePriority), m_LostLife(Result.m_LostLife)
{
    if (Result.m_pHit != nullptr)
    {
        m_Push = Result.m_pHit->GetPush(Who);
    }
}

void CStateDamage_Human::Enter(CActorVehicle& Who)
{
    using Flag = CActorVehicle::HitFlag;

    if (Who.HasHitFlag(Flag::GuardHeld) || Who.HasHitFlag(Flag::GuardBroken))
    {
        capgras::NotBuilt(0x1401FAEC0, "how shades guard, and how they reel when their guard breaks");
    }

    if (Who.HasHitFlag(Flag::Thrown) || Who.HasHitFlag(Flag::ThrownFar) || Who.IsInAir())
    {
        capgras::NotBuilt(0x1401F9FD0, "shades that are thrown through the air: they only fall down");
        Fall(Who);
    }
    else if (Who.HasHitFlag(Flag::Heavy) && m_LostLife >= Who.GetLifeToFall())
    {
        Fall(Who);
    }
    else
    {
        Flinch(Who);
    }
}

void CStateDamage_Human::Flinch(CActorVehicle& Who)
{
    using Flag = CActorVehicle::HitFlag;

    // By the side the hit came from. From behind there is one motion, from the others there are two.
    const bool IsMiddle = Who.HasHitFlag(Flag::Middle) || Who.HasHitFlag(Flag::Heavy);
    const float Speed = IsMiddle ? Draw(1.5f, 1.8f) : Draw(2.0f, 2.5f);
    const int32_t Second = GetCaviaRandom() & 1;
    MotionNumber Motion = IsMiddle ? MotionNumber::DamageMiddleBehind : MotionNumber::DamageSmallBehind;

    if (const HitSide Side = FindSide(Who, m_Push); Side != HitSide::Behind)
    {
        const auto First = Side == HitSide::Left ? (IsMiddle ? MotionNumber::DamageMiddleLeft : MotionNumber::DamageSmallLeft)
                                                 : (IsMiddle ? MotionNumber::DamageMiddleRight : MotionNumber::DamageSmallRight);
        Motion = static_cast<MotionNumber>(static_cast<int32_t>(First) + Second);
    }

    m_Step = Step::Flinches;
    Who.PlayNumber(Motion, { .m_Speed = Speed, .m_bLoops = false, .m_bAnew = true });
}

/**
 * @brief How long somebody lies there, by the share of life that is left. In 0x1401A7DD0 (read), as it is: 1 s, but the longer the more
 * is left between a tenth and four tenths, and the longest below that. Not built: a class can have numbers of its own (0x1405A5F80).
 */
static float DrawLieSeconds(float Share) noexcept
{
    static constexpr float kNoneAbove = 0.5f; // 0x14112B71C and on
    static constexpr float kLeast = 1.0f;
    static constexpr float kMost = 3.0f;
    static constexpr float kFrom = 0.1f;
    static constexpr float kTo = 0.4f;
    static constexpr float kMostExtra = 1.0f;
    static constexpr float kExtraTo = 0.3f;

    if (Share > kNoneAbove)
    {
        return 0.0f;
    }

    const auto Rise = [Share](float To, float Low, float High)
    {
        return Share >= To ? Low : Share <= kFrom ? High : (Share - kFrom) / (To - kFrom) * (High - Low) + Low;
    };
    const snow::DifficultParam& Difficulty = snow::GameDifficult::GetInstance().Get();
    const float Seconds = Rise(kTo, kLeast, kMost) + Draw(0.0f, Rise(kExtraTo, 0.0f, kMostExtra));

    return Seconds * Draw(Difficulty.m_LieLeast, Difficulty.m_LieMost);
}

void CStateDamage_Human::Fall(CActorVehicle& Who)
{
    const Param::ParameterSetAccessor* const pNumbers = Who.GetParameters();
    const bool HasLife = pNumbers != nullptr && pNumbers->GetMaxLife() > 0;
    const float Share = HasLife ? static_cast<float>(pNumbers->GetLife()) / static_cast<float>(pNumbers->GetMaxLife()) : 1.0f;

    m_LieSeconds = DrawLieSeconds(Share);
    m_bFromBehind = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), m_Push) > 0.0f;
    m_Step = Step::Falls;
    Who.PlayNumber(m_bFromBehind ? MotionNumber::FallFromBehind : MotionNumber::FallFromFront, { .m_bLoops = false, .m_bAnew = true });
}

void CStateDamage_Human::Exit(CActorVehicle& Who)
{
    Who.SetLying(false);
}

bool CStateDamage_Human::Execute(CActorVehicle& Who, float Seconds)
{
    switch (m_Step)
    {
    case Step::Falls:
        if (Who.HasMotionEnded())
        {
            m_Step = Step::Lies;
            Who.SetLying(true);
            Who.PlayNumber(m_bFromBehind ? MotionNumber::LieFromBehind : MotionNumber::LieFromFront, { .m_bLoops = true, .m_bAnew = true });
        }

        return false;

    case Step::Lies:
        m_LieSeconds -= Seconds;

        if (m_LieSeconds <= 0.0f)
        {
            m_Step = Step::GetsUp;
            Who.SetLying(false);
            Who.PlayNumber(m_bFromBehind ? MotionNumber::RiseFromBehind : MotionNumber::RiseFromFront,
                           { .m_bLoops = false, .m_bAnew = true });
        }

        return false;

    case Step::Over:
        return true;

    default:
        break;
    }

    if (!Who.HasMotionEnded())
    {
        return false;
    }

    m_Step = Step::Over;
    StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);

    return true;
}

CStateDead_Human::CStateDead_Human(const CActorVehicle& Who)
    : CState(kDeadPriority), m_bWasLying(Who.IsLying()), m_WaitSeconds(Draw(0.8f, 1.2f))
{}

void CStateDead_Human::Enter(CActorVehicle& Who)
{
    const float Speed = Draw(0.8f, 1.2f);
    const auto Second = GetCaviaRandom() & 1;

    // Whoever lies on the ground dies there (inferred: which of its two pairs retail takes comes from a number that was not followed).
    const MotionNumber First = m_bWasLying ? MotionNumber::DieFromFront : MotionNumber::Die;
    const MotionNumber Other = m_bWasLying ? MotionNumber::DieFromBehind : MotionNumber::DieOther;

    Who.PlayNumber(Second != 0 ? Other : First, { .m_Speed = Speed, .m_bLoops = false, .m_bAnew = true });
}

bool CStateDead_Human::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kLongest = 5.0f; // whatever the motion does

    m_bHasEnded = m_bHasEnded || Who.HasMotionEnded() || GetTime() > kLongest;

    if (!m_bHasEnded)
    {
        return false;
    }

    if (m_WaitSeconds > 0.0f)
    {
        m_WaitSeconds -= Seconds;

        return false;
    }

    if (m_FadeLeft == kFadeSeconds)
    {
        capgras::NotBuilt(0x1401940E0, "what is seen and heard when a shade fades away");
    }

    m_FadeLeft -= Seconds;
    Who.Fade(std::clamp(m_FadeLeft / kFadeSeconds, 0.0f, 1.0f));

    if (m_FadeLeft <= 0.0f)
    {
        Who.Vanish();
    }

    return false;
}
