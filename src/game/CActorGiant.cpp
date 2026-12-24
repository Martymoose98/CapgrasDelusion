#include "game/CActorGiant.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <numbers>
#include <span>

#include "capgras/Log.h"
#include "game/ActionMarkers.h"
#include "game/BattleSense.h"
#include "game/CAudioMan.h"
#include "game/CStateBattle_GMC.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"
#include "game/HitBlood.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"
#include "game/StateMessages.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

// ---- states of any giant ---------------------------------------------------------------------------------------------------------------

/** @brief It does not fight, and only stands. Class name from RTTI: CStateBattleEmpty_Giant (0x1401B99C0 makes it, read). */
class CStateBattleEmpty_Giant final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override { Who.StandIdly(); }

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }
};

/** @brief Its blow was turned back, which shakes the hand that struck. Class name from RTTI, 0x1401B5660 (read). */
class CStateFlick_Giant final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override
    {
        static constexpr float kSpeed = 1.5f;
        static constexpr float kBlendSeconds = 0.1f;

        Who.PlayNumber(ToNumber(ChooseHand(Who)),
                       { .m_Speed = kSpeed, .m_BlendSeconds = kBlendSeconds, .m_bLoops = false, .m_bAnew = true });
    }

    bool Execute(CActorVehicle& Who, float /*Seconds*/) override
    {
        if (Who.HasMotionEnded())
        {
            StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
        }

        return false;
    }

private:
    static GiantMotion ChooseHand(const CActorVehicle& Who) noexcept
    {
        switch (static_cast<GiantMotion>(Who.GetPlayingNumber().value_or(ToNumber(GiantMotion::Stand))))
        {
        case GiantMotion::SwingRight:
        case GiantMotion::BackSwingRight:
            return GiantMotion::ShakenRight;

        case GiantMotion::SlamLeft:
        case GiantMotion::SwingLeft:
        case GiantMotion::BackSwingLeft:
            return GiantMotion::ShakenLeft;

        default:
            return (GameRandom::Get() & 1) != 0 ? GiantMotion::ShakenRight : GiantMotion::ShakenLeft;
        }
    }
};

/** @brief It falls for good, dust rises, and it fades away. Class name from RTTI: CStateDeadNormal_Giant (vtable 0x140B1E898). */
class CStateDead_Giant final : public CState<CActorVehicle>
{
public:
    /** @brief 0x1401B9C00 and 0x1401B5560 (read). */
    CStateDead_Giant(void)
        : CState(kPriority), m_WaitSeconds(GameRandom::GetFloat(0.8f, 1.2f)), m_FadeSeconds(GameRandom::GetFloat(8.0f, 10.0f)),
          m_FadeLeft(m_FadeSeconds)
    {}

    void Enter(CActorVehicle& Who) override
    {
        if (Who.IsAlive())
        {
            Who.Kill();
        }

        Who.PlayNumber(ToNumber(GiantMotion::Die), { .m_bLoops = false, .m_bAnew = true });
    }

    /** @brief 0x1401B3F40 and 0x1401B3B00 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override
    {
        static constexpr float kDustFrame = 152.0f;
        static constexpr float kLongest = 5.0f; // whatever the motion does

        if (const float Frame = Who.GetMotionFrame(); !m_bHasDust && Frame >= kDustFrame)
        {
            m_bHasDust = true;
            RaiseDust(Who);
        }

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

        if (m_FadeLeft == m_FadeSeconds)
        {
            Who.SetHasCollision(false);
            Who.FadeAway();
        }

        m_FadeLeft -= Seconds;
        Who.SetColorAlpha(std::clamp(m_FadeLeft / m_FadeSeconds, 0.0f, 1.0f));

        if (m_FadeLeft <= 0.0f)
        {
            Who.Vanish();
        }

        return false;
    }

private:
    static constexpr int32_t kPriority = 8;

    static void RaiseDust(const CActorVehicle& Who)
    {
        static constexpr uint32_t kEffect = 5003;
        static constexpr float kAbove = 1.0f;
        static constexpr float kDepth = 5.0f;

        CMatrix Place = Who.GetWaistMatrix();
        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Who.GetWaist(), kAbove, kDepth);

        if (Floor.m_bHit)
        {
            Place.SetColumn(tp::K_MATH::kTranslationColumn, Floor.m_Point);
            SnowEffectMan::GetInstance().CreateByNumber(kEffect, Place);
        }
    }

    float m_WaitSeconds; // +0x8C
    float m_FadeSeconds; // +0x88
    float m_FadeLeft;
    bool m_bHasDust = false;
    bool m_bHasEnded = false;
};

/**
 * @brief With its last life it falls down and lies there, and a mark comes up on its head. Once that is broken it dies; once the time is
 * over it gets up with a part of its life. Class name from RTTI, with CStateActionMarkerDown_Giant in it.
 */
class CStateActionMarker_Giant final : public CState<CActorVehicle>
{
public:
    explicit CStateActionMarker_Giant(CActorGiantCycrops& Whose) noexcept : CState(kPriority), m_Whose(Whose) {}

    /** @brief 0x1401BBFC0 and 0x1401BBF20 (read). */
    void Enter(CActorVehicle& Who) override
    {
        m_Whose.SetMarked(true);
        Who.GetAttacker().Stop();
        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Who.GetRunner().StopTurning();
        Who.PlayNumber(ToNumber(GiantMotion::Fall), { .m_bLoops = false, .m_bAnew = true });
    }

    /** @brief 0x1401BA5F0 and 0x1401BA8C0 (read). */
    bool Execute(CActorVehicle& Who, float /*Seconds*/) override
    {
        switch (m_Step)
        {
        case Step::Falls:
            if (Who.HasMotionEnded())
            {
                Who.PlayNumber(ToNumber(GiantMotion::Lie), {});
                BringMark(Who);
                m_Step = Step::Lies;
            }

            break;

        case Step::Lies:
            if (m_bIsBroken)
            {
                StateMessages::GetInstance().Send(StateMessage::kDies, Who, Who);
                m_Step = Step::Over;
            }
            else if (m_bIsOver)
            {
                Who.PlayNumber(ToNumber(GiantMotion::Rise), { .m_bLoops = false, .m_bAnew = true });
                Who.GetNumbers().SetLife(GetPartOfLife(Who, kLifeAfterwards));
                m_Step = Step::Rises;
            }

            break;

        case Step::Rises:
            if (Who.HasMotionEnded())
            {
                StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
                m_Step = Step::Over;
            }

            break;

        case Step::Over:
            break;
        }

        return false;
    }

    /** @brief 0x1401BC360 and 0x1401BC3C0 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        static constexpr int32_t kBroken = 241; // for scripts

        switch (Message.m_Number)
        {
        case StateMessage::kMarkIsBroken:
            ScriptCallbacks::GetInstance().AnnounceMessage(kBroken);
            m_bIsBroken = true;

            return true;

        case StateMessage::kMarkIsOver:
            m_bIsOver = true;

            return true;

        case StateMessage::kHurt:
            if (Who.IsAlive())
            {
                m_Whose.Suffer(*static_cast<const DamageResult*>(Message.m_pDetails));

                return true;
            }

            return false;

        default:
            return false;
        }
    }

private:
    enum class Step : uint8_t
    {
        Falls,
        Lies,
        Rises,
        Over,
    };

    static constexpr int32_t kPriority = 7; // below that of dying
    static constexpr float kLifeAfterwards = 0.2f;

    static int32_t GetPartOfLife(CActorVehicle& Who, float Part) noexcept
    {
        static constexpr float kHalf = 0.5f;

        return static_cast<int32_t>(static_cast<float>(Who.GetNumbers().GetMaxLife()) * Part + kHalf);
    }

    void BringMark(CActorVehicle& Who) const
    {
        static constexpr float kPartOfLife = 0.2f;
        static constexpr float kSeconds = 8.0f;
        static constexpr int32_t kMarkIsThere = 299; // for scripts

        ActionMarker Mark;
        Mark.m_Part = CActorGiant::kHeadPart;
        Mark.m_Radius = 0.6f;
        Mark.m_Offset = { 0.0f, 0.4f, 0.0f };
        Mark.m_MaxLife = GetPartOfLife(Who, kPartOfLife);

        ActionMarkers& Marks = ActionMarkers::GetInstance();
        const int32_t Number = Marks.Make(Mark);
        Marks.SetLife(Number, Mark.m_MaxLife - m_Whose.GetMarkDamage());
        Marks.Start(Who, kSeconds);
        ScriptCallbacks::GetInstance().AnnounceMessage(kMarkIsThere);
    }

    CActorGiantCycrops& m_Whose;
    Step m_Step = Step::Falls;
    bool m_bIsBroken = false;
    bool m_bIsOver = false;
};

/** @brief Hears what no other state has heard. Class name from RTTI: 0x1402D5510 and 0x1401BCD30 (read). */
class CStateGlobal_GMC final : public CState<CActorVehicle>
{
public:
    CStateGlobal_GMC(CStateMachine<CActorVehicle>& Machine, CActorGiantCycrops& Whose) noexcept : m_Machine(Machine), m_Whose(Whose) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        switch (Message.m_Number)
        {
        case StateMessage::kHurt:
            if (!Who.IsAlive())
            {
                m_Machine.Change<CStateDead_Giant>();
            }

            m_Whose.Suffer(*static_cast<const DamageResult*>(Message.m_pDetails));

            return true;

        case StateMessage::kDies:
            m_Machine.Change<CStateDead_Giant>();

            return true;

        case StateMessage::kBackToOwnState:
            m_Whose.SetMarked(false);

            if (Who.GetHabits().m_Eagerness < 0.0f)
            {
                m_Machine.Change<CStateBattleEmpty_Giant>();
            }
            else
            {
                m_Machine.Change<CStateBattle_GMC>();
            }

            return true;

        case StateMessage::kTurnedBack:
            if (Who.IsAlive())
            {
                m_Machine.Change<CStateFlick_Giant>();
            }

            return true;

        case StateMessage::kStartScript:
            capgras::NotBuilt(0x1401A8D20, "giants that a script leads (CStateScript_Giant)");

            return false;

        default:
            return false;
        }
    }

private:
    CStateMachine<CActorVehicle>& m_Machine;
    CActorGiantCycrops& m_Whose;
};

// ---- any giant -------------------------------------------------------------------------------------------------------------------------

CActorGiant::CActorGiant(void) : m_Wishes(*this)
{
    SetKind(Kind_Enemy);
    SetBulk(Bulk::Large);
}

CVector CActorGiant::GetAimPoint(int32_t /*Point*/) const noexcept
{
    return GetBonePlace(FindBone("Spine")).GetColumn(tp::K_MATH::kTranslationColumn);
}

bool CActorGiant::IsDown(void) const noexcept
{
    const auto Playing = GetPlayingNumber();

    return Playing && *Playing >= ToNumber(GiantMotion::Fall) && *Playing <= ToNumber(GiantMotion::Rise);
}

int32_t CActorGiant::HandleMessage(const ActorMessage& Message)
{
    switch (Message.m_Number)
    {
    case ActorMessage::kGuardedInTime:
        StateMessages::GetInstance().Send(StateMessage::kTurnedBack, Message.m_pFrom != nullptr ? *Message.m_pFrom : *this, *this);

        return 1;

    case ActorMessage::kMarkIsBroken:
        StateMessages::GetInstance().Send(StateMessage::kMarkIsBroken, *this, *this);

        return 1;

    case ActorMessage::kMarkIsOver:
        StateMessages::GetInstance().Send(StateMessage::kMarkIsOver, *this, *this);

        return 1;

    default:
        return CActorVehicle::HandleMessage(Message);
    }
}

bool CActorGiant::ExecuteFourth(float Seconds)
{
    if (!IsToCome())
    {
        m_Wishes.Execute(Seconds);
    }

    return CActorVehicle::ExecuteFourth(Seconds) && !HasVanished();
}

void CActorGiant::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds);
    CActorVehicle::UpdateModel(Seconds);
}

void CActorGiant::Suffer(const DamageResult& Result) const
{
    static constexpr uint32_t kCry = 34016;
    static constexpr float kCryPercent = 20.0f;

    snow::HitBlood::GetInstance().OnEnemyHurt(*this, Result);

    const bool IsWeapon = Result.m_pHit != nullptr && !Result.m_pHit->Has(DamageFlag_Magic_maybe);

    if (IsAlive() && (IsWeapon || BattleSense::DrawPercent() <= kCryPercent))
    {
        const CVector Place = GetPartPlace(kHeadPart).GetColumn(tp::K_MATH::kTranslationColumn);
        CAudioMan::GetInstance().PlaySe(kCry, &Place);
    }
}

// ---- the one with one eye --------------------------------------------------------------------------------------------------------------

CActorGiantCycrops::CActorGiantCycrops(void)
{
    static constexpr float kFarReach = 45.0f; // the spec has it once more, where retail takes it from

    m_WaistOffset = { 0.0f, 2.0f, 0.0f };
    m_Radius = 1.0f;
    m_HitRadius = 0.0f;
    m_Weight = 200.0f;
    GetNumbers().SetDistances({ .m_AttackReach = 3.5f, .m_Roll_maybe = 15.0f, .m_Dash = kFarReach, .m_Far = 50.0f });
}

void CActorGiantCycrops::Begin(void)
{
    // Whatever strikes it, its life stays above nothing: what comes then is CStateActionMarker_Giant.
    GetNumbers().SetFlag(Param::ParameterSetAccessor::Flag_KeepsGuard, true);
    GetNumbers().SetFlag(Param::ParameterSetAccessor::Flag_NeverDies, GetHabits().m_BlowsToFall > 0);

    GetWishes().SetGlobal(std::make_unique<CStateGlobal_GMC>(GetWishes(), *this));
    GetWishes().SetCurrent(std::make_unique<CStateBattleEmpty_Giant>());
    GetWishes().HandleMessage({ GetHandle(), GetHandle(), StateMessage::kBackToOwnState });
}

int32_t CActorGiantCycrops::HandleMessage(const ActorMessage& Message)
{
    m_MarkDamage += Message.m_Number == ActorMessage::kMarkIsHit ? Message.m_Value : 0;

    return CActorGiant::HandleMessage(Message);
}

bool CActorGiantCycrops::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    static constexpr auto kKeepsLife = Param::ParameterSetAccessor::Flag_KeepsLife;

    CParamSetForVehicle& Numbers = GetNumbers();
    const bool KeptLife = Numbers.Is(kKeepsLife);
    Numbers.SetFlag(kKeepsLife, KeptLife || m_bIsMarked);
    const bool HasHit = CActorGiant::TakeHit(Hit, Result, Ball);
    Numbers.SetFlag(kKeepsLife, KeptLife);

    if (HasHit && !m_bIsMarked && GetHabits().m_BlowsToFall > 0 && HasHitFlag(HitFlag::LifeKept))
    {
        GetWishes().Change<CStateActionMarker_Giant>(*this);
    }

    return HasHit;
}

const char* CActorGiantCycrops::GetOwnMotionName(MotionNumber Number) const noexcept
{
    static constexpr const char* kNames[] = {
        "_01_stay^lo_01",     "_01_stay^lo_02",       "_01_walk^lo_01",    "_01_stayrot^l^lo_01", "_01_stayrot^r^lo_01",
        "_01_stayturn^l^lo_01", "_at_attack_01",      "_at_attack_02",     "_at_attack_03",       "_at_attack_04",
        "_at_attack_05",      "_at_attack_06",        "_at_attack02_01",   "_at_faceattack_01",   "_at_faceattack_02",
        "_at_attack03^shot_01", "_at_attack03^s_01",  "_at_attack03^lo_01", "_at_attack03^e_01",  "_df_shake_01",
        "_dm_damages^w_01",   "_dm_damagem^w_01",     "_dm_damagem^w_02",  "_dm_damagem^ad_01",   "_dm_damagem^ad_02",
        "_dm_damagem^ad_03",  "_dm_damagem^ad_04",    "_dm_damagem^ad_05", "_dm_damagem^ad_06",   "_dm_damagem^ad_07",
        "_dm_damagem^ad_08",  "_dm_damagem^ad_09",    "_dm_damagel^f_01",  "_dm_damagel^f^lo_01", "_dm_damagel^f^re_01",
        "_dm_die_01",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(GiantMotion::Count));

    const auto Index = static_cast<size_t>(Number);

    return Index < std::size(kNames) ? kNames[Index] : "";
}

float CActorGiantCycrops::GetHitBallRadius(int32_t /*Ball*/) const noexcept { return 0.5f; }

CVector CActorGiantCycrops::GetHitBallCenter(int32_t Ball) const noexcept
{
    // The numbers of the places of its model go by hundreds, one for each part of the body, and so many are taken of each. 0x140B1ED30.
    static constexpr int32_t kPlaces[kBallCount] = { 4, 30, 9, 9, 32, 32 };
    static constexpr int32_t kFirstHundred = 4;
    static constexpr int32_t kHundred = 100;

    if (Ball < 0 || Ball >= kBallCount)
    {
        return GetWaist();
    }

    const int32_t Part = (Ball + kFirstHundred) * kHundred + GameRandom::Get() % kPlaces[Ball];

    return GetPartPlace(Part).GetColumn(tp::K_MATH::kTranslationColumn);
}

// ---- its blows -------------------------------------------------------------------------------------------------------------------------

static constexpr int32_t kRightHand = 0; // places of its model
static constexpr int32_t kLeftHand = 2;
static constexpr int32_t kBothHands = 5;

static constexpr uint32_t kSwing = DamageFlag_Heavy | DamageFlag_HasDirection | DamageFlag_Unknown200;

static bool IsBetween(float Frame, float From, float To) noexcept { return Frame >= From && Frame <= To; }

EnemyHit CActorGiantCycrops::MakeHit(int32_t Part, float Radius, const CVector& Offset) const
{
    static constexpr Range kThrow = { 0.5f, 0.75f };
    static constexpr Range kBonus = { 0.5f, 0.6f };

    EnemyHit Hit;
    Hit.m_ThrowForce = kThrow.Draw();
    Hit.m_Bonus = kBonus.Draw();
    Hit.m_FirstPart = Part;
    Hit.m_Radius = Radius;
    Hit.m_Offset = Offset;

    if (const Param::ParameterSetAccessor* const pNumbers = GetParameters())
    {
        Hit.m_Life = pNumbers->GetAttack();
        Hit.m_Guard = pNumbers->GetGuardAttack();
    }

    return Hit;
}

/** @brief How far round a swing pushes from some frame on, in half circles; between the two by chance. */
struct PushOfSwing
{
    float m_From;
    Range m_Turn;
};

/** @brief The direction ahead, turned to the left by a part of a half circle. */
static CVector TurnAhead(const CActor& Who, float HalfCircles) noexcept
{
    const CVector Ahead = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CMatrix Turn = tp::K_MATH::MakeRotationY(HalfCircles * std::numbers::pi_v<float>);

    return tp::K_MATH::Transform(Turn, Ahead);
}

/** @brief A hand that comes round pushes along its way, the further round the later. The stronger throw is that of 0x1401BA950, too. */
static void PushAlong(const CActor& Who, CAttacker::Hits& Hits, std::span<const PushOfSwing> Pushes, bool ToLeft, float Frame)
{
    static constexpr Range kThrow = { 0.8f, 1.2f };

    const PushOfSwing* pNow = nullptr;

    for (const PushOfSwing& Next : Pushes)
    {
        pNow = Frame > Next.m_From ? &Next : pNow;
    }

    const float Turn = pNow != nullptr ? pNow->m_Turn.Draw() : 0.0f;
    const CVector Direction = pNow != nullptr ? TurnAhead(Who, ToLeft ? Turn : -Turn) : CVector{};
    const float Throw = kThrow.Draw();

    for (EnemyHit& Hit : Hits)
    {
        if (Hit.m_Flags != 0)
        {
            Hit.m_Direction = Direction;
            Hit.m_ThrowForce = Throw;
        }
    }
}

bool CActorGiantCycrops::GetSwingHits(CAttacker::Hits& Hits, bool IsRight, float Frame) const
{
    static constexpr PushOfSwing kPushes[] = {
        { 0.0f, { -0.1f, 0.1f } }, { 85.0f, { 0.15f, 0.35f } }, { 90.0f, { 0.4f, 0.6f } }, { 95.0f, { 0.5f, 0.7f } }
    };
    static constexpr float kRadius = 1.2f;

    if (!IsBetween(Frame, 82.0f, 100.0f))
    {
        return false;
    }

    // The left hand is the mirror of the right one, but for a little height.
    const float Side = IsRight ? 1.0f : -1.0f;
    const int32_t Hand = IsRight ? kRightHand : kLeftHand;
    Hits[0] = MakeHit(Hand, kRadius, { 0.3f * Side, IsRight ? 0.0f : 0.2f, 0.0f });
    Hits[0].m_Flags = kSwing;

    if (IsBetween(Frame, 88.0f, 98.0f))
    {
        Hits[1] = Hits[0];
        Hits[1].m_Offset = { 1.6f * Side, -0.3f, 0.0f };
        Hits[1].m_SameBlowAs = 0;
    }

    PushAlong(*this, Hits, kPushes, IsRight, Frame);

    return true;
}

bool CActorGiantCycrops::GetBackSwingHits(CAttacker::Hits& Hits, bool IsRight, float Frame) const
{
    static constexpr PushOfSwing kPushes[] = { { 0.0f, { -0.1f, 0.1f } },
                                               { 70.0f, { 0.15f, 0.35f } },
                                               { 75.0f, { 0.4f, 0.6f } },
                                               { 80.0f, { 0.65f, 0.85f } },
                                               { 89.0f, { 0.0f, 0.0f } } };
    static constexpr float kRadius = 1.2f;
    static constexpr float kRadiusOfArm = 1.0f;

    if (!IsBetween(Frame, 65.0f, 90.0f))
    {
        return false;
    }

    const float Side = IsRight ? 1.0f : -1.0f;
    const int32_t Hand = IsRight ? kRightHand : kLeftHand;
    Hits[0] = MakeHit(Hand, kRadius, { 0.2f * Side, 0.0f, 0.0f });
    Hits[0].m_Flags = kSwing;

    if (IsBetween(Frame, 70.0f, 89.0f))
    {
        Hits[1] = Hits[0];
        Hits[1].m_Radius = kRadiusOfArm;
        Hits[1].m_Offset = { 1.2f * Side, 0.0f, 0.0f };
        Hits[1].m_SameBlowAs = 0;
        Hits[2] = Hits[1];
        Hits[2].m_Offset = { 2.2f * Side, -0.8f, 0.0f };
    }

    PushAlong(*this, Hits, kPushes, !IsRight, Frame);

    return true;
}

bool CActorGiantCycrops::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr uint32_t kSlam = DamageFlag_ThrowsFar | DamageFlag_SparesGuard;

    switch (static_cast<GiantMotion>(Motion))
    {
    case GiantMotion::Roar: // only when it strikes with it
        Hits[0] = MakeHit(EnemyHit::kNoPart, 4.0f, {});
        Hits[0].m_Flags = DamageFlag_Heavy | DamageFlag_Throws;
        Hits[0].m_Bonus = GameRandom::GetFloat(1.0f, 1.1f);

        return IsBetween(Frame, 100.0f, 180.0f);

    case GiantMotion::SwingRight:
    case GiantMotion::SwingLeft:
        return GetSwingHits(Hits, Motion == ToNumber(GiantMotion::SwingRight), Frame);

    case GiantMotion::BackSwingRight:
    case GiantMotion::BackSwingLeft:
        return GetBackSwingHits(Hits, Motion == ToNumber(GiantMotion::BackSwingRight), Frame);

    case GiantMotion::SlamLeft:
        Hits[0] = MakeHit(kLeftHand, 1.2f, { -0.5f, 0.2f, -0.8f });
        Hits[0].m_Flags = kSlam;
        Hits[0].m_Bonus = GameRandom::GetFloat(1.0f, 1.1f);
        Hits[1] = Hits[0];
        Hits[1].m_Offset = { -1.6f, -1.4f, -0.8f };
        Hits[1].m_SameBlowAs = 0;

        return IsBetween(Frame, 103.0f, 110.0f);

    case GiantMotion::SlamBoth_maybe:
        Hits[0] = MakeHit(kBothHands, 1.0f, { 0.0f, 0.2f, 0.1f });
        Hits[0].m_Flags = kSlam;

        return IsBetween(Frame, 162.0f, 172.0f);

    default:
        return false;
    }
}

bool CActorGiantCycrops::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const
{
    static constexpr CAttacker::TrailOfMotion kRows[] = {
        { 6, { 5002, 0, 0, 76.0f, 100.0f } },
        { 7, { 5002, 2, 2, 100.0f, 110.0f } },
        { 8, { 5002, 0, 0, 67.0f, 89.0f } },
        { 9, { 227, 5, 5, 161.0f, 169.0f } },
        { 10, { 5002, 2, 2, 76.0f, 100.0f } },
        { 11, { 5002, 2, 2, 67.0f, 89.0f } },
    };

    return CAttacker::FindTrails(kRows, static_cast<int32_t>(Motion), Trails);
}
