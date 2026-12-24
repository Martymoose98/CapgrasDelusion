#include "game/CActorHansel.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <numbers>
#include <utility>

#include "game/ActionMarkers.h"
#include "game/BattleSense.h"
#include "game/CCamera.h"
#include "game/CStateBattle_Hansel.h"
#include "game/CStateDamage_Hansel.h"
#include "game/CStateScript.h"
#include "game/DamageInfo.h"
#include "game/HitBlood.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/StateMessages.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

CActorHansel::CActorHansel(void) : m_Wishes(*this)
{
    SetKind(Kind_Enemy);
    m_WaistOffset = { 0.0f, 1.7f, 0.0f };
    m_Radius = 1.5f;
    m_HitRadius = 1.5f;
    m_Weight = 100.0f;
    SetBulk(Bulk::Middle);
    GetNumbers().SetDistances({ .m_AttackReach = 4.0f, .m_Roll_maybe = 8.0f, .m_Dash = 12.0f, .m_Far = 100.0f });
}

void CActorHansel::Begin(void)
{
    m_Wishes.SetGlobal(std::make_unique<CStateGlobal_Hansel>(*this));
    StartBattle(HanselDeed::Think);
}

float CActorHansel::GetApproachSpeed(void) const noexcept
{
    static constexpr float kUsual = 0.5f;
    static constexpr float kFast = 0.8f;

    return m_Mood == Mood::Rages ? kFast : kUsual;
}

void CActorHansel::StartBattle(HanselDeed First) { m_Wishes.Change<CStateBattle_Hansel>(*this, First); }

bool CActorHansel::IsLed(void) const noexcept { return dynamic_cast<const CStateScript_Human*>(m_Wishes.GetCurrent()) != nullptr; }

CActorHansel* CActorHansel::GetOther(void) const noexcept { return dynamic_cast<CActorHansel*>(Find(m_Other)); }

float CActorHansel::GetHitBallRadius(int32_t Ball) const noexcept
{
    static constexpr float kSpear = 2.0f;

    return Ball == kSpearBall ? kSpear : CActorHuman::GetHitBallRadius(Ball);
}

CVector CActorHansel::GetHitBallCenter(int32_t Ball) const noexcept
{
    static constexpr float kHalf = 0.5f;
    static constexpr int32_t kEnds[] = { 0, 1 }; // of the spear, places of its model

    if (Ball != kSpearBall)
    {
        return CActorHuman::GetHitBallCenter(Ball);
    }

    const auto GetEnd = [this](int32_t Part) { return GetPartPlace(Part).GetColumn(tp::K_MATH::kTranslationColumn); };

    return (GetEnd(kEnds[0]) + GetEnd(kEnds[1])) * kHalf;
}

// ---- what it is told -------------------------------------------------------------------------------------------------------------------

int32_t CActorHansel::HandleMessage(const ActorMessage& Message)
{
    switch (Message.m_Number)
    {
    case ActorMessage::kGuardedInTime:
        StateMessages::GetInstance().Send(StateMessage::kTurnedBack, Message.m_pFrom != nullptr ? *Message.m_pFrom : *this, *this);

        return 1;

    case ActorMessage::kMarkIsHit:
        m_MarkDamage += Message.m_Value;

        return 1;

    case ActorMessage::kMarkIsBroken:
        m_MarkDamage = 0;
        StateMessages::GetInstance().Send(StateMessage::kMarkIsBroken, *this, *this);

        return 1;

    case ActorMessage::kMarkIsOver:
        StateMessages::GetInstance().Send(StateMessage::kMarkIsOver, *this, *this);

        return 1;

    case ActorMessage::kSceneBegins:
        SetOpacity(1.0f);
        [[fallthrough]];

    default:
        return CActorHuman::HandleMessage(Message);
    }
}

int32_t CActorHansel::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kHasOther = 301;
    static constexpr int32_t kPhase = 302;

    switch (Number)
    {
    case kHasOther:
        if (const auto* const pOther = dynamic_cast<const CActorHansel*>(ScriptActors::GetInstance().Find(Value)))
        {
            m_Other = pOther->GetHandle();
        }

        return 0;

    case kPhase:
        SetPhase(static_cast<Phase>(Value));

        return 0;

    default:
        return CActorHuman::HandleScriptMessage(Number, Value);
    }
}

void CActorHansel::EnterPhase(Phase New)
{
    // 373: 0x140196AA0 (read).
    GetSteering().Stop();
    GetRunner().Stand(true);
    GetRunner().StopTurning();
    ClearPush();

    m_Phase = New;
    m_bGuardsThis = false;
    LowerGuard();
    GetNumbers().SetFlag(Param::ParameterSetAccessor::Flag_NeverDies, true);
}

void CActorHansel::SetPhase(Phase New)
{
    static constexpr float kTwoThirds = 2.0f; // times the share at which the first of the two is done for

    const Habits& Numbers = GetHabits();
    EnterPhase(New);

    switch (New)
    {
    case Phase::Statue:
    case Phase::Both:
        GetNumbers().SetLife(GetNumbers().GetMaxLife());
        m_GuardCount = 0;
        SetMood(Mood::Calm);
        break;

    case Phase::First:
        GetNumbers().SetLife(GetPartOfLife(Numbers.m_LifeShares[1]));
        SetMood(IsFirst() ? Mood::Rages : Mood::Guards);
        break;

    case Phase::Second:
        if (!IsFirst())
        {
            GetNumbers().SetLife(GetPartOfLife(Numbers.m_LifeShares[2] * kTwoThirds));
            SetMood(Mood::Rages);
        }

        break;

    case Phase::Over:
        SetMood(Mood::Calm);
        break;
    }

    ThinkAnew();
}

void CActorHansel::SetMood(Mood New, float TimeRate) noexcept
{
    m_Mood = New;
    m_TimeRate = TimeRate;
}

void CActorHansel::SetMood(Mood New)
{
    static constexpr float kUsual = 1.1f;
    static constexpr float kFast = 1.3f;
    static constexpr uint32_t kEyesOfFirst = 1204;
    static constexpr uint32_t kEyesOfSecond = 1203;

    SetMood(New, New == Mood::Rages ? kFast : kUsual);
    UpdateEyes(IsFirst() ? kEyesOfFirst : kEyesOfSecond);
}

void CActorHansel::UpdateEyes(uint32_t Effect)
{
    static constexpr int32_t kEyes[] = { 53, 54 }; // places of its model

    for (const int32_t Eye : kEyes)
    {
        if (m_Phase == Phase::Statue || m_Phase == Phase::Over)
        {
            GetOwnEffects().Remove(Effect, Eye);
        }
        else
        {
            GetOwnEffects().Add(*this, Effect, Eye);
        }
    }
}

// ---- a frame ---------------------------------------------------------------------------------------------------------------------------

bool CActorHansel::IsBeforePlayer(void) const
{
    const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr || m_Phase == Phase::Statue || m_Phase == Phase::Over)
    {
        return false;
    }

    const CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector ToCamera = Camera - pPlayer->GetWaist();
    const CVector ToBoss = GetWaist() - pPlayer->GetWaist();
    const bool IsNearer = tp::K_MATH::GetLength(Camera - GetWaist()) < tp::K_MATH::GetLength(ToCamera);

    // In the quarter round the way to the camera.
    static constexpr float kQuarter = std::numbers::pi_v<float> / 4.0f;
    const float Aside = std::remainder(std::atan2(ToBoss.m_X, ToBoss.m_Z) - std::atan2(ToCamera.m_X, ToCamera.m_Z),
                                       2.0f * std::numbers::pi_v<float>);

    return IsNearer && std::fabs(Aside) <= kQuarter;
}

bool CActorHansel::ExecuteFourth(float Seconds)
{
    static constexpr float kInTheWay = 0.98f; // of its pixels

    if (!IsToCome())
    {
        m_Wishes.Execute(Seconds * m_TimeRate);
        SetOpacity(IsBeforePlayer() ? kInTheWay : 1.0f);
    }

    return CActorHuman::ExecuteFourth(Seconds * m_TimeRate) && !HasVanished();
}

void CActorHansel::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds * m_TimeRate);
    CActorHuman::UpdateModel(Seconds * m_TimeRate);
}

// ---- life and guard --------------------------------------------------------------------------------------------------------------------

int32_t CActorHansel::GetPartOfLife(float Part) const noexcept
{
    static constexpr float kHalf = 0.5f;

    const Param::ParameterSetAccessor* const pNumbers = GetParameters();

    return pNumbers != nullptr ? static_cast<int32_t>(static_cast<float>(pNumbers->GetMaxLife()) * Part + kHalf) : 0;
}

float CActorHansel::GetLifeShare(void) const noexcept
{
    static constexpr float kHalf = 0.5f;

    const CActorHansel* const pOther = GetOther();
    const float Own = CActorHuman::GetLifeShare();

    return pOther != nullptr ? (Own + pOther->CActorHuman::GetLifeShare()) * kHalf : Own;
}

void CActorHansel::RaiseGuard(void) noexcept
{
    ++m_GuardCount;
    m_bHasGuardUp = true;
}

bool CActorHansel::IsToChange(void) const noexcept
{
    const CActorHansel* const pOther = GetOther();
    const float Lost = static_cast<float>(m_GuardCount + 1) * GetHabits().m_LifeShares[0];

    return pOther != nullptr && pOther->IsAlive() && GetParameters() != nullptr && GetParameters()->GetLife() <= GetPartOfLife(1.0f - Lost);
}

bool CActorHansel::CanGuard(void) const noexcept
{
    static constexpr int32_t kFirst = 10;
    static constexpr int32_t kLast = 75;

    // From 10 on: blows, falling, rising, being blown away, the stab, the spin, the shots and the howl.
    static constexpr uint64_t kBusy = 0x8FF8'20F7'BB80'043FULL; // 0x1401CA09C, a table of bytes
    static constexpr uint64_t kBusyLater = 0x3ULL;
    static constexpr int32_t kBits = 64;

    const int32_t Bit = GetPlayingNumber() ? static_cast<int32_t>(*GetPlayingNumber()) - kFirst : -1;

    if (Bit < 0 || Bit > kLast - kFirst)
    {
        return true;
    }

    return ((Bit < kBits ? kBusy >> Bit : kBusyLater >> (Bit - kBits)) & 1) == 0;
}

bool CActorHansel::IsGuarding(const CVector& /*Way*/) const noexcept { return m_bHasGuardUp || m_bGuardsThis; }

bool CActorHansel::IsStriking(void) const noexcept
{
    const MotionNumber Playing = GetPlayingNumber().value_or(MotionNumber::Stand);

    return CActorHuman::IsStriking() || (Playing >= ToNumber(HanselMotion::StabStart) && Playing <= ToNumber(HanselMotion::AimEnd));
}

void CActorHansel::Suffer(const DamageResult& Result) const { snow::HitBlood::GetInstance().OnEnemyHurt(*this, Result); }

void CActorHansel::FallToMark(const DamageResult& Result, int32_t Percent, float ShareAfterwards)
{
    m_Wishes.Change<CStateActionMarker_Hansel>(*this, Result, Percent, ShareAfterwards);
}

bool CActorHansel::MeetsNothingSoft(const DamageInfo& Hit, DamageResult& Result)
{
    if (m_bIsMarked || ActionMarkers::GetInstance().IsOn(*this))
    {
        Result.m_Flags |= DamageResult_None | DamageResult_Life;
        StateMessages::GetInstance().Send(StateMessage::kHurt, *this, *this, &Result);

        return true;
    }

    if (m_Phase == Phase::Statue)
    {
        Result.m_Flags |= DamageResult_None;

        return true;
    }

    if (m_bHasGuardUp)
    {
        // A blade comes back from it as from a guard at the right moment.
        Result.m_Flags |= Hit.Has(DamageFlag_Magic_maybe) ? DamageResult_GuardHeld : (DamageResult_InTime | DamageResult_None);

        return true;
    }

    return false;
}

bool CActorHansel::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    static constexpr float kLittleMore = 0.2f; // of its life, when it gets up again

    if (MeetsNothingSoft(Hit, Result))
    {
        return m_bHasGuardUp;
    }

    // Retail throws the dice twice.
    const float Chance = GetHabits().m_EvadeChance;
    m_bGuardsThis = Ball == 0 && CanGuard() && Chance >= BattleSense::DrawPercent() && Chance >= BattleSense::DrawPercent();

    const bool HasHit = CActorHuman::TakeHit(Hit, Result, Ball);
    m_bGuardsThis = false;
    Result.m_Flags |= std::exchange(m_bIsParried, false) ? DamageResult_InTime : 0u;

    if (!HasHit)
    {
        return false;
    }

    const Habits& Numbers = GetHabits();

    if (m_Phase == Phase::Both)
    {
        const CActorHansel* const pOther = GetOther();

        // It does not lose more than that before the other one takes over.
        if (IsToChange())
        {
            GetNumbers().SetLife(GetPartOfLife(1.0f - static_cast<float>(m_GuardCount + 1) * Numbers.m_LifeShares[0]));
        }

        if (const float Share = GetLifeShare(); pOther != nullptr && Share <= Numbers.m_LifeShares[1])
        {
            GetNumbers().SetLife(GetNumbers().GetLife() + static_cast<int32_t>(static_cast<float>(GetNumbers().GetMaxLife()) * 2.0f *
                                                                              (Numbers.m_LifeShares[1] - Share)));
            FallToMark(Result, Numbers.m_BlowsToFall, std::min(CActorHuman::GetLifeShare() + kLittleMore, 1.0f));
        }
    }
    else if (m_Phase == Phase::First && IsFirst() && (GetLifeShare() <= Numbers.m_LifeShares[2] || HasHitFlag(HitFlag::LifeKept)))
    {
        FallToMark(Result, Numbers.m_LaterMarks[0], kLittleMore);
    }
    else if (m_Phase == Phase::Second && !IsFirst() && HasHitFlag(HitFlag::LifeKept))
    {
        FallToMark(Result, Numbers.m_LaterMarks[1], kLittleMore);
    }

    return true;
}

// ---- its motions and blows -------------------------------------------------------------------------------------------------------------

const char* CActorHansel::GetOwnMotionName(MotionNumber Number) const noexcept
{
    static constexpr const char* kNames[] = {
        "_at_attack01^s_01", "_at_attack01^lo_01", "_at_attack01^e_01", "_at_attack03^s_01", "_at_attack03^lo_01", "_at_attack03^e_01",
        "_at_magic02^s_01",  "_at_magic02^lo_01",  "_at_magic02^e_01",  "_01_sguard^s_01",   "_01_sguard^lo_01",   "_01_sguard^e_01",
        "_01_howl^s_01",     "_01_howl^lo_01",     "_01_howl^e_01",     "_ev_guardian_01",   "_ev_guardian_02",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(HanselMotion::Last) - static_cast<size_t>(HanselMotion::First) + 1);

    const int32_t Index = static_cast<int32_t>(Number) - static_cast<int32_t>(HanselMotion::First);

    return Index >= 0 && Index < static_cast<int32_t>(std::size(kNames)) ? kNames[Index] : nullptr;
}

bool CActorHansel::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    // Places of its model. A blow with the spear is a row of balls from one to another.
    static constexpr int32_t kGrip = 0;
    static constexpr int32_t kTip = 57;
    static constexpr int32_t kShoulder = 300;
    static constexpr int32_t kElbow = 52;
    static constexpr int32_t kOtherHand = 2;
    static constexpr int32_t kOtherFist = 3;

    static constexpr uint32_t kMiddle = DamageFlag_Unknown200 | DamageFlag_Middle;
    static constexpr float kThrust = 0.9f; // the radius of one of four balls along the spear
    static constexpr float kThrustAside = 0.35f;
    static constexpr float kThrustFrom = 0.8f;
    static constexpr float kThrustStep = 1.8f;
    static constexpr Range kThrow = { 0.5f, 0.75f }; // 0x1401ABFC0
    static constexpr Range kLightBonus = { 0.3f, 0.6f };
    static constexpr Range kMiddleBonus = { 0.5f, 0.8f };
    static constexpr Range kStrong = { 0.8f, 1.0f };
    static constexpr Range kThrowInRage = { 0.7f, 0.9f };
    static constexpr Range kBonusInRage = { 1.5f, 2.5f }; // more than counts
    static constexpr float kSpinRadius = 3.0f;

    const Param::ParameterSetAccessor* const pNumbers = GetParameters();
    const int32_t Attack = pNumbers != nullptr ? pNumbers->GetAttack() : 0;
    const auto IsIn = [Frame](float From, float To) { return Frame >= From && Frame <= To; };
    const bool Rages = m_Mood == Mood::Rages;

    EnemyHit Row;
    Row.m_Flags = kMiddle | (Rages ? DamageFlag_Heavy : 0u);
    Row.m_Life = Attack;
    Row.m_Guard = pNumbers != nullptr ? pNumbers->GetGuardAttack() : 0;
    Row.m_ThrowForce = Rages ? kThrowInRage.Draw() : kThrow.Draw();
    Row.m_Bonus = Rages ? kBonusInRage.Draw() : kLightBonus.Draw();
    Hits = {};

    switch (static_cast<int32_t>(Motion))
    {
    case 10:
        Row.m_FirstPart = kGrip;
        Row.m_LastPart = kTip;
        Row.m_BallCount = 3;
        Row.m_Bonus = Rages ? Row.m_Bonus : kMiddleBonus.Draw();
        Hits[0] = Row;

        return IsIn(120.0f, 130.0f);

    case 11:
        Row.m_FirstPart = IsIn(80.0f, 93.0f) ? kElbow : kShoulder;
        Row.m_LastPart = kTip;
        Row.m_BallCount = 5;
        Hits[0] = Row;

        return IsIn(70.0f, 104.0f);

    case 12:
        Row.m_FirstPart = kShoulder;
        Row.m_BallCount = 1;
        Row.m_Radius = kThrust;

        for (size_t Index = 0; Index < Hits.size(); ++Index)
        {
            Hits[Index] = Row;
            Hits[Index].m_ThrowForce = Rages ? Row.m_ThrowForce : kThrow.Draw();
            Hits[Index].m_Offset = { kThrustAside * GetSide(), 0.0f, kThrustFrom + kThrustStep * static_cast<float>(Index) };
            Hits[Index].m_SameBlowAs = Index > 0 ? 0 : EnemyHit::kNoHit;
        }

        return IsIn(80.0f, 110.0f);

    // First the free hand on the ground, then the spear.
    case 13:
        Row.m_BallCount = 3;
        Row.m_Bonus = kStrong.Draw();
        Row.m_NewBlowAt = 140.0f;

        if (IsIn(123.0f, 128.5f))
        {
            Row.m_Flags = kMiddle | DamageFlag_SparesGuard;
            Row.m_ThrowForce = kThrow.Draw();
            Row.m_FirstPart = kOtherHand;
            Row.m_LastPart = kOtherFist;
            Hits[0] = Row;

            return true;
        }

        Row.m_Flags = DamageFlag_Unknown200 | DamageFlag_Heavy;
        Row.m_ThrowForce = kStrong.Draw();
        Row.m_FirstPart = kGrip;
        Row.m_LastPart = kTip;
        Hits[0] = Row;

        return IsIn(167.0f, 174.0f);

    // The jump: on the way up, and from its highest point on.
    case 14:
        Row.m_Flags = IsIn(60.0f, 100.0f) ? DamageFlag_Throws : DamageFlag_ThrowsFar;
        Row.m_Life = static_cast<int32_t>(static_cast<float>(Attack) * 1.2f);
        Row.m_ThrowForce = kThrow.Draw();
        Row.m_Bonus = IsIn(60.0f, 100.0f) ? 0.0f : 5.0f;
        Row.m_Radius = IsIn(60.0f, 100.0f) ? 1.5f : 3.0f;
        Row.m_NewBlowAt = 100.0f;
        Hits[0] = Row;

        return IsIn(60.0f, 140.0f);

    case 15:
        Row.m_Flags = DamageFlag_ThrowsFar;
        Row.m_NewBlowEvery = 0.1f;
        Row.m_Life = static_cast<int32_t>(static_cast<float>(Attack) * 1.5f);
        Row.m_ThrowForce = kThrow.Draw();
        Row.m_Bonus = 0.0f;
        Row.m_FirstPart = kGrip;
        Row.m_LastPart = kTip;
        Row.m_BallCount = 5;
        Hits[0] = Row;

        return IsIn(190.0f, 248.0f);

    case static_cast<int32_t>(HanselMotion::Spin):
        Row.m_Flags = DamageFlag_ThrowsFar | DamageFlag_SparesGuard;
        Row.m_ThrowForce = kStrong.Draw();
        Row.m_Bonus = kStrong.Draw();
        Row.m_Radius = kSpinRadius;
        Row.m_NewBlowEvery = 0.2f;
        Hits[0] = Row;

        return true;

    default:
        return false;
    }
}

bool CActorHansel::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const
{
    static constexpr CAttacker::TrailOfMotion kRows[] = {
        { 10, { 227, 0, 1, 120.0f, 130.0f } },
        { 11, { 227, 0, 1, 65.0f, 105.0f } },
        { 12, { 227, 0, 1, 95.0f, 130.0f } },
        { 13, { 227, 0, 1, 168.0f, 173.0f } },
        { 65, { 227, 0, 1, -1.0f, -1.0f } },
        { 65, { 3347, 0, EnemyHit::kNoPart, -1.0f, -1.0f } },
        { 65, { 3347, 1, EnemyHit::kNoPart, -1.0f, -1.0f } },
    };

    return CAttacker::FindTrails(kRows, static_cast<int32_t>(Motion), Trails);
}
