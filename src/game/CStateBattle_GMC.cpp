#include "game/CStateBattle_GMC.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>

#include "capgras/Log.h"
#include "game/BulletMan.h"
#include "game/CAudioMan.h"
#include "game/CSteeringGiant.h"
#include "game/CameraShaker.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/EnemySpec.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"
#include "game/ScreenEffects.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using Quarter = BattleSense::Quarter;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

static constexpr Range kStaySeconds = { 1.0f, 3.0f };
static constexpr Range kApproachSeconds = { 1.0f, 6.0f };
static constexpr Range kCautionSeconds = { 2.0f, 5.0f };
static constexpr float kLookAngle = 0.17453293f; // ten degrees

// ---- what it wants ---------------------------------------------------------------------------------------------------------------------

void CStateBattle_GMC::Enter(CActorVehicle& Who) { Begin(Who, Deed::Stay, Who.FindTarget()); }

void CStateBattle_GMC::Exit(CActorVehicle& Who)
{
    StopTrail();
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
}

void CStateBattle_GMC::Think(CActorVehicle& Who)
{
    const snow::CycropsSpec& Spec = snow::EnemySpecs::GetInstance().GetCycrops();
    const CParamSetForVehicle& Numbers = Who.GetNumbers();
    const CActor* const pTarget = Who.FindTarget();

    if (pTarget == nullptr)
    {
        Begin(Who, Deed::LookRound, nullptr);

        return;
    }

    const float Distance = BattleSense::GetDistance(Who, *pTarget);

    if (Distance > Numbers.GetFarDistance())
    {
        Begin(Who, Deed::IsTooFar, pTarget);
    }
    else if (m_Deed == Deed::Attack)
    {
        Begin(Who, Deed::Pause, pTarget);
    }
    else if (Distance <= Numbers.GetAttackReach())
    {
        Begin(Who, Who.WantsToAttack() ? Deed::Attack : Deed::Pause, pTarget);
    }
    else if (Distance > Numbers.GetDashDistance() || !Who.WantsToAttackFromAfar() ||
             BattleSense::GetQuarter(Who, pTarget->GetPosition()) != Quarter::Ahead ||
             (Distance > Spec.m_SureDistance && BattleSense::DrawPercent() <= Spec.m_ComesNearerPercent))
    {
        Begin(Who, Deed::Approach, pTarget);
    }
    else
    {
        const bool CanRoar = Distance >= Spec.m_RoarNearest && Distance <= Spec.m_RoarFarthest;
        Begin(Who, CanRoar && BattleSense::DrawPercent() <= Spec.m_RoarPercent ? Deed::Roar : Deed::Attack, pTarget);
    }
}

/** @brief 0x1401BD190 (read): as long as it waits after a blow, by how eager it is. */
static Range GetPause(const CActorVehicle& Who) noexcept
{
    static constexpr float kSlowness = 100.0f;
    static constexpr Range kMood = { 1.2f, 2.0f };
    static constexpr Range kMore = { 0.5f, 1.5f };

    const float Seconds = kSlowness / (kMood.Draw() * BattleSense::GetEagerness(Who)) + kMore.Draw();

    return { Seconds, Seconds };
}

void CStateBattle_GMC::Begin(CActorVehicle& Who, Deed New, const CActor* pTarget)
{
    m_Deed = New;
    m_SecondsLeft = 0.0f;

    switch (New)
    {
    case Deed::Attack:
        m_BlowsInRow = 0;
        Strike(Who, ChooseBlow(Who, *pTarget), 0.0f);
        break;

    case Deed::Roar:
    {
        static constexpr float kBlendSeconds = 0.2f;

        m_FrameBefore = 0.0f;
        m_SpitSeconds = 0.0f;
        m_bHasAimed = false;
        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Who.GetRunner().StopTurning();
        Who.PlayNumber(ToNumber(GiantMotion::Roar), { .m_BlendSeconds = kBlendSeconds, .m_bLoops = false, .m_bAnew = true });
        break;
    }

    case Deed::Approach:
        ComeNearer(Who, *pTarget, kApproachSeconds);
        break;

    case Deed::Pause:
        ComeNearer(Who, *pTarget, GetPause(Who));
        break;

    case Deed::IsTooFar:
        // 0x1401A7970 (read), but for what it does without seeing anybody.
        m_SecondsLeft = kCautionSeconds.Draw();

        if (BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent() &&
            BattleSense::GetQuarter(Who, pTarget->GetPosition()) == Quarter::Ahead)
        {
            Who.GetSteering().Change<CSteeringSeek_Giant>(pTarget->GetPosition());
        }
        else
        {
            Who.GetSteering().Change<CSteeringLook_Giant>(*pTarget, kLookAngle);
        }

        break;

    case Deed::LookRound:
        capgras::NotBuilt(0x1401B75C0, "giants that wander about as long as they see nobody (CStateBattlePatrol_Giant)");
        [[fallthrough]];

    case Deed::Stay:
        m_SecondsLeft = kStaySeconds.Draw();

        if (pTarget != nullptr)
        {
            Who.GetSteering().Change<CSteeringLook_Giant>(*pTarget, kLookAngle);
        }
        else
        {
            Who.GetSteering().Change<CSteeringStay_Giant>();
        }

        break;
    }
}

void CStateBattle_GMC::ComeNearer(CActorVehicle& Who, const CActor& Target, Range Seconds)
{
    static constexpr Range kNear = { 0.8f, 1.2f }; // parts of the reach of its blows
    static constexpr Range kWalkSeconds = { 2.0f, 4.0f };
    static constexpr Range kLookSeconds = { 2.0f, 4.0f };
    static constexpr Range kLookAngles = { 0.1f, 0.2f }; // radians
    static constexpr float kTurnSeconds = 5.0f;
    static constexpr float kTurnFrames = 160.0f; // as long as the motion of a turn takes, about
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr Range kTurnSpeed = { 1.2f, 1.5f };

    m_SecondsLeft = Seconds.Draw();

    const float Reach = Who.GetNumbers().GetAttackReach();
    const bool IsNear = BattleSense::GetDistance(Who, Target) <= Reach;
    const Quarter Where = BattleSense::GetQuarter(Who, Target.GetPosition());

    if (!IsNear && Where == Quarter::Ahead)
    {
        CSteeringSeek_Giant& Seek = Who.GetSteering().Change<CSteeringSeek_Giant>(Target.GetPosition());
        Seek.m_Near = Reach * kNear.Draw();
        Seek.m_TimeLimit = kWalkSeconds.Draw();

        return;
    }

    // Where the other one will be when it has turned; not worth it if that is somewhere else than now.
    const float Ahead = kTurnFrames / kTurnSpeed.Draw() / kFramesPerSecond;
    const CVector Goal = Target.GetPosition() + Target.GetVelocity() * Ahead;

    if (!IsNear && BattleSense::GetQuarter(Who, Goal) == Where)
    {
        const float Speed = snow::EnemySpecs::GetInstance().GetCycrops().m_TurnSpeed;
        Who.GetSteering().Change<CSteeringTurn_Giant>(Goal, Speed).m_TimeLimit = kTurnSeconds;
    }
    else
    {
        Who.GetSteering().Change<CSteeringLook_Giant>(Target, kLookAngles.Draw()).m_TimeLimit = kLookSeconds.Draw();
    }
}

bool CStateBattle_GMC::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kNearEnough = 0.5f; // part of the far distance

    const CActor* const pTarget = Who.FindTarget();
    bool IsOver = false;

    switch (m_Deed)
    {
    case Deed::Attack:
        IsOver = GoOnStriking(Who, pTarget, Seconds);
        break;

    case Deed::Roar:
        IsOver = GoOnRoaring(Who, pTarget, Seconds);
        break;

    case Deed::Approach:
    case Deed::Pause:
    case Deed::IsTooFar:
        // Retail's steering knows whom it follows.
        if (auto* const pSeek = dynamic_cast<CSteeringSeek*>(Who.GetSteering().GetCurrent()); pSeek != nullptr && pTarget != nullptr)
        {
            pSeek->SetGoal(pTarget->GetPosition());
        }

        m_SecondsLeft -= Seconds;
        IsOver = m_SecondsLeft <= 0.0f || pTarget == nullptr || Who.GetSteering().IsDone() ||
                 (m_Deed == Deed::IsTooFar &&
                  BattleSense::GetDistance(Who, *pTarget) <= Who.GetNumbers().GetFarDistance() * kNearEnough);
        break;

    case Deed::Stay:
    case Deed::LookRound:
        m_SecondsLeft -= Seconds;
        IsOver = m_SecondsLeft <= 0.0f || (m_Deed == Deed::LookRound && pTarget != nullptr);
        break;
    }

    if (IsOver)
    {
        StopTrail();
        Think(Who);
    }

    return false;
}

// ---- its blows -------------------------------------------------------------------------------------------------------------------------

struct CStateBattle_GMC::Swing
{
    enum class Kind : uint8_t
    {
        Swing,
        BackSwing,
        Slam,
    };

    GiantMotion m_Motion;
    Kind m_Kind;
    int32_t m_Part;      // of the model: what strikes
    bool m_bGoesToLeft;  // the hand, and with it what it throws
    float m_ActFrame;    // when it throws, or meets the ground
    float m_AgainFrame;  // from here on another blow can follow
    float m_SparksFrom;  // for one that throws, what burns round the hand
    float m_SparksTo;
    uint32_t m_Trail;    // 332: 0x1401BB480 (read), an effect that goes along with the part
    float m_TrailFrom;
    float m_TrailTo;
};

const CStateBattle_GMC::Swing* CStateBattle_GMC::FindSwing(GiantMotion Motion) noexcept
{
    using Kind = Swing::Kind;

    static constexpr float kNever = -1.0f;
    static constexpr int32_t kRight = 0;
    static constexpr int32_t kLeft = 2;
    static constexpr int32_t kBoth = 5;
    static constexpr uint32_t kTrail = 5002;
    static constexpr uint32_t kTrailOfBoth = 227;

    static constexpr Swing kSwings[] = {
        { GiantMotion::SwingRight, Kind::Swing, kRight, true, 90.0f, 130.0f, 80.0f, 100.0f, kTrail, 76.0f, 100.0f },
        { GiantMotion::SwingLeft, Kind::Swing, kLeft, false, 90.0f, 130.0f, 80.0f, 100.0f, kTrail, 76.0f, 100.0f },
        { GiantMotion::BackSwingRight, Kind::BackSwing, kRight, false, 71.0f, 136.0f, 68.0f, 88.0f, kTrail, 67.0f, 89.0f },
        { GiantMotion::BackSwingLeft, Kind::BackSwing, kLeft, true, 71.0f, 136.0f, 68.0f, 88.0f, kTrail, 67.0f, 89.0f },
        { GiantMotion::SlamLeft, Kind::Slam, kLeft, false, 107.0f, kNever, kNever, kNever, kTrail, 100.0f, 110.0f },
        { GiantMotion::SlamBoth_maybe, Kind::Slam, kBoth, false, 169.0f, kNever, kNever, kNever, kTrailOfBoth, 161.0f, 169.0f },
    };

    const auto IsIt = [Motion](const Swing& Next) { return Next.m_Motion == Motion; };
    const auto* const pFound = std::find_if(std::begin(kSwings), std::end(kSwings), IsIt);

    return pFound != std::end(kSwings) ? pFound : nullptr;
}

GiantMotion CStateBattle_GMC::ChooseBlow(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kStraightAhead = 0.1f; // radians
    static constexpr size_t kMost = 3;

    const CVector Place = Target.GetPosition();
    const Quarter Where = BattleSense::GetQuarter(Who, Place);
    const bool IsToLeft = BattleSense::IsToLeft(Who, Place);
    m_bThrows = BattleSense::GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach();

    std::array<GiantMotion, kMost> Choice;
    int32_t Count = 0;
    const auto Offer = [&Choice, &Count](bool Condition, GiantMotion Which)
    {
        if (Condition)
        {
            Choice[static_cast<size_t>(Count++)] = Which;
        }
    };

    if (m_bThrows)
    {
        // The hand that comes round from the other side, or the near one back.
        const bool IsAside = BattleSense::GetAngleTo(Who, Target) > kStraightAhead;
        Offer(true, IsToLeft ? GiantMotion::SwingRight : GiantMotion::SwingLeft);
        Offer(IsAside, IsToLeft ? GiantMotion::BackSwingLeft : GiantMotion::BackSwingRight);
    }
    else
    {
        Offer(Where != Quarter::Behind, IsToLeft ? GiantMotion::SwingLeft : GiantMotion::SwingRight);
        Offer(Where != Quarter::Ahead, IsToLeft ? GiantMotion::BackSwingLeft : GiantMotion::BackSwingRight);
        Offer(IsToLeft, GiantMotion::SlamLeft);
    }

    // Retail throws the dice for each, and the greatest number wins: the same as one throw for all.
    return Count > 0 ? Choice[static_cast<size_t>(GameRandom::Get() % Count)] : GiantMotion::SwingRight;
}

void CStateBattle_GMC::Strike(CActorVehicle& Who, GiantMotion Motion, float FromFrame)
{
    static constexpr float kBlendSeconds = 0.4f;

    // One blow after the other makes it faster: from the fourth on, up to the tenth.
    static constexpr int32_t kFirstFaster = 4;
    static constexpr int32_t kFastest = 10;
    static constexpr Range kFasterSpeeds = { 1.1f, 1.4f };

    const float Share = static_cast<float>(std::min(m_BlowsInRow, kFastest) - kFirstFaster) / static_cast<float>(kFastest - kFirstFaster);
    const float Speed = m_BlowsInRow < kFirstFaster ? 1.0f : kFasterSpeeds.m_Least + (kFasterSpeeds.m_Most - kFasterSpeeds.m_Least) * Share;

    StopTrail();
    m_FrameBefore = FromFrame;
    m_SparkSeconds = 0.0f;
    Who.GetSteering().Stop();
    Who.PlayNumber(ToNumber(Motion),
                   { .m_Speed = Speed, .m_BlendSeconds = kBlendSeconds, .m_StartFrame = FromFrame, .m_bLoops = false, .m_bAnew = true });
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetRunner().StopTurning();
    Who.GetAttacker().Start();
}

bool CStateBattle_GMC::StrikeAgain(CActorVehicle& Who, const CActor& Target, GiantMotion Now)
{
    if (BattleSense::GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach())
    {
        return false;
    }

    const CVector Place = Target.GetPosition();
    const Quarter Where = BattleSense::GetQuarter(Who, Place);
    const bool IsToLeft = BattleSense::IsToLeft(Who, Place);
    const bool IsBehind = BattleSense::IsBehind(Who, Place);

    // From which frame on the next blow is seen: the hand is on its way already.
    static constexpr float kSwingAfterSwing = 50.0f;
    static constexpr float kSwingAfterBack = 57.0f;
    static constexpr float kBackAfterSwing = 50.0f;
    static constexpr float kLeftBackAfterSwing = 44.0f;
    static constexpr float kBackAfterBack = 35.0f;

    const bool IsRightHand = Now == GiantMotion::SwingRight || Now == GiantMotion::BackSwingRight;
    const bool IsSwing = Now == GiantMotion::SwingRight || Now == GiantMotion::SwingLeft;

    const bool CanBackRight = !IsToLeft && (Where == Quarter::Behind || Where == Quarter::Right);
    const bool CanBackLeft = IsToLeft && (Where == Quarter::Behind || Where == Quarter::Left);
    const bool CanSwingLeft = !IsBehind && (Where == Quarter::Ahead || Where == Quarter::Left);
    const bool CanSwingRight = !IsBehind && (Where == Quarter::Ahead || Where == Quarter::Right);

    const auto Swing = [&](GiantMotion Next)
    {
        m_BlowsInRow += IsSwing ? 1 : 0;
        Strike(Who, Next, IsSwing ? kSwingAfterSwing : kSwingAfterBack);

        return true;
    };

    const auto SwingBack = [&](GiantMotion Next, float FromFrame)
    {
        m_BlowsInRow = 0;
        Strike(Who, Next, FromFrame);

        return true;
    };

    // In the order in which retail asks, which is another one for each of the four.
    if (Now == GiantMotion::SwingRight)
    {
        return CanBackRight  ? SwingBack(GiantMotion::BackSwingRight, kBackAfterSwing)
               : CanSwingLeft ? Swing(GiantMotion::SwingLeft)
                              : false;
    }

    if (Now == GiantMotion::SwingLeft)
    {
        return CanSwingRight ? Swing(GiantMotion::SwingRight)
               : CanBackLeft ? SwingBack(GiantMotion::BackSwingLeft, kLeftBackAfterSwing)
                             : false;
    }

    if (IsRightHand)
    {
        return CanSwingRight ? Swing(GiantMotion::SwingRight) : CanBackLeft ? SwingBack(GiantMotion::BackSwingLeft, kBackAfterBack) : false;
    }

    return CanSwingLeft ? Swing(GiantMotion::SwingLeft) : CanBackRight ? SwingBack(GiantMotion::BackSwingRight, kBackAfterBack) : false;
}

bool CStateBattle_GMC::GoOnStriking(CActorVehicle& Who, const CActor* pTarget, float Seconds)
{
    static constexpr uint32_t kSpark = 180;
    static constexpr float kSparkSeconds = 1.0f / 60.0f; // retail makes one in each frame

    const auto Motion = static_cast<GiantMotion>(Who.GetPlayingNumber().value_or(ToNumber(GiantMotion::Stand)));
    const Swing* const pSwing = FindSwing(Motion);

    if (pSwing == nullptr)
    {
        return true;
    }

    m_Frame = Who.GetMotionFrame();
    UpdateTrail(Who, *pSwing);

    if (pSwing->m_Kind == Swing::Kind::Slam)
    {
        if (HasPassed(pSwing->m_ActFrame))
        {
            Slam(Who, *pSwing);
        }
    }
    else
    {
        const snow::CycropsSpec& Spec = snow::EnemySpecs::GetInstance().GetCycrops();
        const bool IsBack = pSwing->m_Kind == Swing::Kind::BackSwing;
        const char* const pShake = (IsBack ? Spec.m_BackSwingShake : Spec.m_SwingShake).Get();

        if (pShake != nullptr && HasPassed(IsBack ? Spec.m_BackSwingShakeFrame : Spec.m_SwingShakeFrame))
        {
            const CVector Place = Who.GetPosition();
            camera_shaker::GetInstance().ShakeByName(pShake, ShakeLayer::Enemy, &Place);
        }

        if (pTarget != nullptr && HasPassed(pSwing->m_AgainFrame) && StrikeAgain(Who, *pTarget, Motion))
        {
            return false;
        }

        if (m_bThrows && HasPassed(pSwing->m_ActFrame))
        {
            Throw(Who, pTarget, *pSwing);
        }

        if (m_bThrows && m_Frame >= pSwing->m_SparksFrom && m_Frame <= pSwing->m_SparksTo)
        {
            for (m_SparkSeconds += Seconds; m_SparkSeconds >= kSparkSeconds; m_SparkSeconds -= kSparkSeconds)
            {
                SnowEffectMan::GetInstance().CreateByNumber(kSpark, Who.GetPartPlace(pSwing->m_Part));
            }
        }
    }

    m_FrameBefore = m_Frame;

    return Who.HasMotionEnded();
}

void CStateBattle_GMC::UpdateTrail(CActorVehicle& Who, const Swing& Which)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if (HasPassed(Which.m_TrailFrom))
    {
        m_Trail = Effects.CreateByNumber(Which.m_Trail, Who.GetPartPlace(Which.m_Part));
    }

    if (m_Frame > Which.m_TrailTo)
    {
        StopTrail();
    }
    else if (tp::effect_lib::CEffect* const pTrail = Effects.Find(m_Trail))
    {
        pTrail->SetTransform(Who.GetPartPlace(Which.m_Part));
    }
}

void CStateBattle_GMC::StopTrail(void)
{
    SnowEffectMan::GetInstance().Stop(m_Trail, false);
    m_Trail = {};
}

/** @brief A bullet of the giant's: both kinds that it has are as strong as its magic, and heavy. */
static void Shoot(CActorVehicle& Who, int32_t Number, const CMatrix& Place)
{
    static constexpr float kLeastStrength = 0.1f;

    BulletOrder Order;
    Order.m_Flags = DamageFlag_Heavy;

    BulletShot Shot;
    Shot.m_Number = Number;
    Shot.m_Strength = std::max(static_cast<float>(Who.GetNumbers().GetMagicAttack_maybe()), kLeastStrength);
    Shot.m_Shooter = Who.GetHandle();
    Shot.m_Place = Place;
    Shot.m_pOrder = &Order;
    BulletMan::GetInstance().Make(Shot);
}

void CStateBattle_GMC::Throw(CActorVehicle& Who, const CActor* pTarget, const Swing& Which) const
{
    static constexpr int32_t kBullet = 396;
    static constexpr float kHalfCircle = 180.0f;

    const CVector Hand = Who.GetPartPlace(Which.m_Part).GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Ahead = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Left = Who.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    CVector Way = Ahead;

    if (pTarget != nullptr)
    {
        const CVector ToTarget = pTarget->GetHitBallCenter(0) - Hand;
        const bool IsAhead = BattleSense::GetQuarter(Who, pTarget->GetPosition()) == Quarter::Ahead;
        const bool IsOnWay = BattleSense::IsToLeft(Who, pTarget->GetPosition()) == Which.m_bGoesToLeft;

        // To the side to which the hand goes it always reaches; to the other one only a little, and not on the way back.
        const float ThrowAngle = snow::EnemySpecs::GetInstance().GetCycrops().m_ThrowAngle * kPi / kHalfCircle;
        const float Most = Which.m_Kind == Swing::Kind::Swing ? ThrowAngle : 0.0f;
        const float Yaw = std::remainder(std::atan2(ToTarget.m_X, ToTarget.m_Z) - std::atan2(Ahead.m_X, Ahead.m_Z), 2.0f * kPi);

        if (IsAhead && (IsOnWay || std::fabs(Yaw) < Most))
        {
            Way = ToTarget;
        }
        else if (IsOnWay)
        {
            Way = Which.m_bGoesToLeft ? Ahead + Left : Ahead - Left;
        }
    }

    Shoot(Who, kBullet, LookAlong(tp::K_MATH::GetDirection(Way), kUp, Hand));
}

void CStateBattle_GMC::Slam(CActorVehicle& Who, const Swing& Which) const
{
    static constexpr int32_t kWave = 311;
    static constexpr uint32_t kEffect = 5001;
    static constexpr uint32_t kSound = 518;
    static constexpr float kAbove = 1.0f;
    static constexpr float kDepth = 5.0f;
    static constexpr float kOverGround = 0.02f;

    const CVector Hand = Who.GetPartPlace(Which.m_Part).GetColumn(tp::K_MATH::kTranslationColumn);
    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Hand, kAbove, kDepth);

    if (!Floor.m_bHit)
    {
        return;
    }

    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Floor.m_Point + kUp * kOverGround);
    Shoot(Who, kWave, Place);
    SnowEffectMan::GetInstance().CreateByNumber(kEffect, Place);
    CAudioMan::GetInstance().PlaySe(kSound, &Floor.m_Point);
    capgras::NotBuilt(0x1403466D0, "the motions of the camera that the program holds itself (a giant that strikes the ground)");
}

// ---- its roar --------------------------------------------------------------------------------------------------------------------------

bool CStateBattle_GMC::GoOnRoaring(CActorVehicle& Who, const CActor* pTarget, float Seconds)
{
    static constexpr float kFrom = 120.0f;
    static constexpr float kTo = 200.0f;
    static constexpr float kSpitSeconds = 0.05f;
    static constexpr float kBlurDistance = 1.2f; // parts of the far distance

    if (Who.GetPlayingNumber() != ToNumber(GiantMotion::Roar))
    {
        return true;
    }

    m_Frame = Who.GetMotionFrame();

    if (pTarget != nullptr && HasPassed(kFrom) &&
        BattleSense::GetDistance(Who, *pTarget) <= Who.GetNumbers().GetFarDistance() * kBlurDistance)
    {
        // The same as in ScriptPathScenes, from the middle of the picture: 0x1403598E0 (read).
        static constexpr float kMiddle = 0.5f;
        static constexpr float kLength = 0.02f;
        static constexpr float kStrength = 0.2f;
        static constexpr float kBlurSeconds = 1.0f;

        snow::ScreenEffects::GetInstance().SetRadialBlurOnScreen(kMiddle, kMiddle, { kLength, kStrength, 1.0f }, kBlurSeconds);
    }

    if (pTarget != nullptr && m_Frame >= kFrom && m_Frame <= kTo)
    {
        for (m_SpitSeconds += Seconds; m_SpitSeconds >= kSpitSeconds; m_SpitSeconds -= kSpitSeconds)
        {
            Spit(Who, *pTarget, (m_Frame - kFrom) / (kTo - kFrom));
        }
    }

    m_FrameBefore = m_Frame;

    return Who.HasMotionEnded();
}

void CStateBattle_GMC::Spit(CActorVehicle& Who, const CActor& Target, float Share)
{
    static constexpr int32_t kBullet = 398;
    static constexpr float kAimPercent = 40.0f;
    static constexpr float kHighPercent = 50.0f;
    static constexpr float kHighest = -0.25f * kPi; // these rise at first, and come down to the ground little by little
    static constexpr Range kWideYaw = { -0.4f * kPi, 0.4f * kPi };
    static constexpr Range kNarrow = { -0.1f * kPi, 0.1f * kPi };
    static constexpr Range kRoll = { -kPi, kPi };
    static constexpr int32_t kLeftAxis = tp::K_MATH::kLeftColumn;
    static constexpr int32_t kUpAxis = tp::K_MATH::kUpColumn;
    static constexpr int32_t kForwardAxis = tp::K_MATH::kForwardColumn;

    const CVector Waist = Who.GetWaist();
    const CVector Way = Target.GetHitBallCenter(0) - Waist;
    const CMatrix ToTarget = LookAlong(tp::K_MATH::GetDirection({ Way.m_X, 0.0f, Way.m_Z }), kUp, Waist);
    const bool Aims = !m_bHasAimed && BattleSense::DrawPercent() <= kAimPercent;
    CMatrix Place = Aims || BattleSense::GetQuarter(Who, Target.GetPosition()) == Quarter::Ahead ? ToTarget : Who.GetWaistMatrix();

    if (Aims)
    {
        m_bHasAimed = true;
    }
    else
    {
        const bool IsHigh = BattleSense::DrawPercent() <= kHighPercent;
        const float Pitch = IsHigh ? GameRandom::GetFloat(kHighest, kHighest - kHighest * Share) : kNarrow.Draw();
        Place = BulletMan::TurnAbout(Place, kLeftAxis, Pitch);
        Place = BulletMan::TurnAbout(Place, kUpAxis, IsHigh ? kWideYaw.Draw() : kNarrow.Draw());
    }

    Shoot(Who, kBullet, BulletMan::TurnAbout(Place, kForwardAxis, kRoll.Draw()));
}
