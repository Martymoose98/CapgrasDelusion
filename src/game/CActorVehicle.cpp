#include "game/CActorVehicle.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMotion.h"
#include "game/ActorPlayable.h"
#include "game/CAudioMan.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptTable.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CVector;
using tp::mot::MotionPackages;

CActorVehicle::CActorVehicle(int32_t ChannelCount) noexcept : CActorBodyBase(ChannelCount), m_Runner(*this), m_Steering(*this) {}

int32_t CActorVehicle::FindNumber(MotionNumber Number)
{
    static constexpr const char* kNames[] = {
        "_01_stay^lo_01",         "_01_walk^lo_01",         "_01_dash^lo_01",        "_01_run^lo_01",
        "_01_stayrot^l^lo_01",    "_01_stayturn^l^lo_01",   "_01_stay^lo_04",        "_01_stayrot^l^lo_04",
        "_01_stayturn^l^lo_04",   "_02_land_01",            "_at_attack_01",         "_at_attack_02",
        "_at_attack_03",          "_at_attack_04",          "_at_attack_05",         "_at_attack_06",
        "_df_guardstay^lo_01",    "_df_guardwalk^f^lo_01",  "_df_guardwalk^l^lo_01", "_df_guard_01",
        "_df_break_01",           "_df_guardrot^l^lo_01",   "_df_guardturn^l^lo_01", "_dm_damageS^b_01",
        "_dm_damageS^l_01",       "_dm_damageS^l_02",       "_dm_damageS^r_01",      "_dm_damageS^r_02",
        "_dm_damageM^b_01",       "_dm_damageM^l_01",       "_dm_damageM^l_02",      "_dm_damageM^r_01",
        "_dm_damageM^r_02",       "_dm_damageL^f_01",       "_dm_damageL^f^lo_01",   "_dm_damageL^f^re_01",
        "_dm_damageL^f^die_01",   "_dm_damageL^b_01",       "_dm_damageL^b^lo_01",   "_dm_damageL^b^re_01",
        "_dm_damageL^b^die_01",   "_dm_blow^f_01",          "_dm_blowDamage^f_01",   "_dm_damageL^f^lo_01",
        "_dm_blowDamage^f^re_01", "_dm_damageL^f^die_01",   "_dm_blow^f_02",         "_dm_blowDamage^f_02",
        "_dm_damageL^b^lo_01",    "_dm_blowDamage^f^re_02", "_dm_damageL^b^die_01",  "_dm_die_01",
        "_dm_die_02",             "_dm_fall^lo_01",         "_dm_faint^lo_01",       "_dm_flick_01",
        "_01_stay^lo_02",         "_dmgAir",                "_dmgAirDrop",           "_dmgAirLand",
        "_dmgSAir_f",             "_df_stepstay^lo_01",     "_df_step^b^lo_01",      "_df_step^l^lo_01",
        "_df_step^r^lo_01",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(MotionNumber::FirstOwn));

    const auto Index = static_cast<size_t>(Number);
    std::optional<int32_t>& Known = m_MotionsByNumber[Index];

    if (!GetMotion().IsCreated())
    {
        return MotionPackages::kNoMotion;
    }

    if (!Known)
    {
        const char* const pOwn = GetOwnMotionName(Number);
        Known = GetMotion().Find(pOwn != nullptr ? pOwn : Index < std::size(kNames) ? kNames[Index] : "");
    }

    return *Known;
}

bool CActorVehicle::HasMotion(MotionNumber Number) { return FindNumber(Number) != MotionPackages::kNoMotion; }

bool CActorVehicle::PlayNumber(MotionNumber Number, const MotionWish& Wish)
{
    const bool Plays = PlayIndex(FindNumber(Number), Wish);
    m_PlayingNumber = Plays ? std::optional(Number) : std::nullopt;

    return Plays;
}

bool CActorVehicle::PlayIndex(int32_t Motion, const MotionWish& Wish)
{
    if (Motion == MotionPackages::kNoMotion || !GetMotion().IsCreated())
    {
        return false;
    }

    // The speed goes over to a new one little by little, but not from forwards to backwards.
    const float Before = m_Runner.GetMotionSpeed();
    const bool IsOtherWay = Before * Wish.m_Speed < 0.0f;
    const bool IsAtOnce = Wish.m_bAnew || IsOtherWay;

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Wish.m_bLoops;
    Order.m_BlendTime = Wish.m_BlendSeconds;
    Order.m_Start = Wish.m_bAnew ? tp::mot::MotionOrder::Start::Anew : tp::mot::MotionOrder::Start::GoOn;
    Order.m_Speed = IsAtOnce ? Wish.m_Speed : Before;
    m_Runner.SetMotionSpeed(Wish.m_Speed, IsAtOnce);
    m_PlayingNumber.reset();
    Order.m_Frame = Wish.m_StartFrame;

    if (Wish.m_StartShare > 0.0f)
    {
        const tp::mot::Cmf Data = GetMotion().GetMotions().Get(Motion);
        Order.m_Frame = Data.IsValid() ? Wish.m_StartShare * static_cast<float>(Data.GetFrameCount() - 1) : 0.0f;
    }

    return Play(0, Order);
}

bool CActorVehicle::IsStriking(void) const noexcept
{
    static constexpr int32_t kBlows = 6;

    return m_PlayingNumber && static_cast<uint32_t>(*m_PlayingNumber) - static_cast<uint32_t>(MotionNumber::FirstAttack) < kBlows;
}

bool CActorVehicle::IsDown(void) const noexcept
{
    // 33 to 50 but for 41 and 46: falling, lying, rising, dying there, being blown away.
    static constexpr uint64_t kMotions = 0x7BDFE00000000;

    return m_PlayingNumber && (kMotions >> static_cast<uint32_t>(*m_PlayingNumber) & 1) != 0;
}

CVector CActorVehicle::GetMarkerPlace(void) const noexcept
{
    static constexpr CVector kOverHead = { 0.0f, 0.5f, 0.0f }; // 0x140AE2CA0

    return GetPartPlace(ModelParts::Number_Head).GetColumn(tp::K_MATH::kTranslationColumn) + kOverHead;
}

void CActorVehicle::OnWall(const CollisionHit& Wall)
{
    StateMessages::GetInstance().Send(StateMessage::kAtWall, *this, *this, &Wall);
}

bool CActorVehicle::PlayIndexAndStop(int32_t Motion, const MotionWish& Wish)
{
    m_Steering.Stop();
    m_Runner.Stand(true);
    m_Runner.StopTurning();

    return PlayIndex(Motion, Wish);
}

void CActorVehicle::SetScriptMode(bool IsOn)
{
    StateMessages::GetInstance().Send(IsOn ? StateMessage::kStartScript : StateMessage::kEndScript, *this, *this);
}

void CActorVehicle::ResetStatus(void) noexcept
{
    CActorBodyBase::ResetStatus();
    SetScriptMode(false);
}

int32_t CActorVehicle::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kIsUsed = 206;
    static constexpr int32_t kMarkIsBroken = 241;
    static constexpr int32_t kMarkIsOver = 242;
    static constexpr int32_t kDies = 310;

    // As if the player had pressed the button there. Scripts begin a talk with that.
    if (Number == kIsUsed)
    {
        HandleMessage({ ActorMessage::kUsed, snow::PlayableManager::GetInstance().GetPlayer() });

        return 0;
    }

    int32_t Told = 0;

    switch (Number)
    {
    case kMarkIsBroken:
        Told = StateMessage::kMarkIsBroken;
        break;
    case kMarkIsOver:
        Told = StateMessage::kMarkIsOver;
        break;
    case kDies:
        Told = StateMessage::kDies;
        break;
    default:
        return CActorBodyBase::HandleScriptMessage(Number, Value);
    }

    StateMessages::GetInstance().Send(Told, *this, *this);

    return 0;
}

void CActorVehicle::DoForScript(const snow::ScriptAction& Action)
{
    using Kind = snow::ScriptAction::Kind;

    int32_t Number = StateMessage::kScriptStay;

    switch (Action.m_Kind)
    {
    case Kind::Look:
        Number = StateMessage::kScriptTurn;
        break;
    case Kind::Seek:
        Number = StateMessage::kScriptSeek;
        break;
    case Kind::PlayMotion:
        Number = StateMessage::kScriptMotion;
        break;
    default:
        break;
    }

    if (!HandleStateMessage({ GetHandle(), GetHandle(), Number, 0.0f, &Action }) && Action.m_OnDone)
    {
        capgras::Log("a script wants something of somebody whom it does not lead");
        Action.m_OnDone();
    }
}

float CActorVehicle::GetLifeShare(void) const noexcept
{
    const int32_t Most = m_Numbers.GetMaxLife();

    return Most > 0 ? static_cast<float>(m_Numbers.GetLife()) / static_cast<float>(Most) : 1.0f;
}

void CActorVehicle::OnTouch(CActor& Other)
{
    static constexpr TouchDetails kStops = { true };

    StateMessages::GetInstance().Send(StateMessage::kTouched, Other, *this, &kStops);
}

void CActorVehicle::OnBlocked(CActor& Other)
{
    static constexpr TouchDetails kGoesOn = { false };

    StateMessages::GetInstance().Send(StateMessage::kTouched, Other, *this, &kGoesOn);
}

void CActorVehicle::OnNear(CActor& Other) { StateMessages::GetInstance().Send(StateMessage::kNear, Other, *this); }

bool CActorVehicle::IsInMoveArea(void) const
{
    return m_MoveArea < 0 || ScriptCallbacks::GetInstance().IsInArea(m_MoveArea, GetPosition(), GetPosition());
}

CVector CActorVehicle::GetHome(const CVector& Start) const
{
    const ScriptCallbacks& Areas = ScriptCallbacks::GetInstance();
    const ScriptArea* const pArea = m_MoveArea >= 0 ? Areas.FindArea(m_MoveArea) : nullptr;

    return pArea == nullptr || Areas.IsInArea(m_MoveArea, Start, Start) ? Start : pArea->m_Center;
}

bool CActorVehicle::ExecuteFourth(float Seconds)
{
    static constexpr float kLooksEach = 1.0f; // second, on average

    if (IsToCome())
    {
        return CActorBodyBase::ExecuteFourth(Seconds);
    }

    m_Steering.Execute(Seconds);

    if (GameRandom::GetShare() * kLooksEach <= Seconds && !IsInMoveArea() && !IsNearTarget())
    {
        StateMessages::GetInstance().Send(StateMessage::kOutside, *this, *this);
    }

    m_Runner.Execute();
    m_Attacker.Update(*this, Seconds);

    return CActorBodyBase::ExecuteFourth(Seconds);
}

void CActorVehicle::ComeForth(float Seconds, bool Fades)
{
    m_SecondsToCome = Seconds;
    m_bTakesShape = Fades;

    if (IsToCome())
    {
        SetShown(false);
    }
    else if (Fades)
    {
        TakeShape();
    }
}

/** @brief 0x140197030 (read) for 28 and 29, but for those of one place whose enemies sound otherwise. */
void CActorVehicle::PlayBulkSound(uint32_t Small) const
{
    static constexpr uint32_t kMore[] = { 0, 2000, 3996 }; // for each bulk

    const CVector Place = GetPosition();
    CAudioMan::GetInstance().PlaySe(Small + kMore[static_cast<size_t>(m_Bulk)], &Place);
}

void CActorVehicle::TakeShape(void)
{
    static constexpr float kShapeSeconds = 1.0f; // 0x1401942CD
    static constexpr uint32_t kSound = 6066;
    static constexpr uint32_t kEffect = 158; // 0x140196CA0 (read), as the next
    static constexpr uint32_t kEffectOfLarge = 598;
    static constexpr float kSizeOfSmall = 0.4f; // 0x140AD78F0

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const uint32_t Number = m_Bulk == Bulk::Large ? kEffectOfLarge : kEffect;
    tp::effect_lib::CEffect* const pEffect = Effects.Find(Effects.CreateByNumber(Number, GetMatrix()));

    if (pEffect != nullptr && m_Bulk == Bulk::Small)
    {
        pEffect->SetScale({ kSizeOfSmall, kSizeOfSmall, kSizeOfSmall, kSizeOfSmall });
    }

    PlayBulkSound(kSound);
    m_SecondsToShape = kShapeSeconds;
    m_bHasHitBall = false;
    SetShown(false);
}

void CActorVehicle::FadeAway(void) const
{
    static constexpr uint32_t kSound = 6067;

    PlayBulkSound(kSound);
}

void CActorVehicle::Burn(float Share)
{
    static constexpr float kPercent = 0.01f; // it goes percent by percent

    Param::ParameterSetAccessor* const pNumbers = GetParameters();

    if (pNumbers == nullptr || !IsAlive() || !IsSolid() || !BurnsInLight())
    {
        return;
    }

    m_bBurns = true;
    m_BurnedShare += Share;

    const float Whole = std::floor(m_BurnedShare / kPercent) * kPercent;
    const int32_t Loss = static_cast<int32_t>(static_cast<float>(pNumbers->GetMaxLife()) * Whole);

    if (Loss <= 0)
    {
        return;
    }

    m_BurnedShare -= Whole;

    if (pNumbers->Is(Param::ParameterSetAccessor::Flag_Invulnerable) || pNumbers->Is(Param::ParameterSetAccessor::Flag_KeepsLife))
    {
        return;
    }

    const int32_t Left = pNumbers->GetLife() - Loss;
    pNumbers->SetLife(std::max(Left, pNumbers->Is(Param::ParameterSetAccessor::Flag_NeverDies) ? 1 : 0));

    if (pNumbers->GetLife() <= 0)
    {
        Kill();
        StateMessages::GetInstance().Send(StateMessage::kDies, *this, *this);
    }
}

void CActorVehicle::ShowBurning(void)
{
    static constexpr uint32_t kEffect = 612;        // 0x140196CA0 (read) for 24
    static constexpr uint32_t kEffectOfLarge = 613;
    static constexpr uint32_t kSound = 70590;       // 0x140197030 (read) for 26
    static constexpr float kFadeSeconds = 0.2f;

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    CAudioMan& Audio = CAudioMan::GetInstance();
    const CVector Place = GetWaist();

    if (!std::exchange(m_bBurns, false))
    {
        Effects.Stop(std::exchange(m_BurnEffect, {}), false);
        Audio.Stop(std::exchange(m_BurnSound, {}), kFadeSeconds);

        return;
    }

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(m_BurnEffect))
    {
        pEffect->SetTransform(GetWaistMatrix());
    }
    else
    {
        m_BurnEffect = Effects.CreateByNumber(m_Bulk == Bulk::Large ? kEffectOfLarge : kEffect, GetWaistMatrix());
        m_BurnSound = Audio.PlaySe(kSound, &Place);
    }
}

/** @brief The start of 0x1400FCFB0 (read), and the state in which it waits: 0x1401A5AB0 and 0x1401A8D60 (read). */
void CActorVehicle::UpdateComing(float Seconds)
{
    if (IsToCome())
    {
        m_SecondsToCome -= Seconds;

        if (!IsToCome())
        {
            SetShown(true);

            if (m_bTakesShape)
            {
                TakeShape();
            }
        }
    }
    else if (m_SecondsToShape > 0.0f)
    {
        m_SecondsToShape = std::max(0.0f, m_SecondsToShape - Seconds);
        m_bHasHitBall = m_SecondsToShape == 0.0f;
        SetShown(true);
        SetColorAlpha(1.0f - m_SecondsToShape);
    }
}

void CActorVehicle::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& /*Hit*/)
{
    const int32_t Number = Result.Has(DamageResult_GuardHeld) ? StateMessage::kHasMetGuard
                           : Result.Has(DamageResult_InTime)  ? StateMessage::kTurnedBack
                           : Result.Has(DamageResult_Life)    ? StateMessage::kHasHit
                                                              : 0;

    if (Number != 0)
    {
        StateMessages::GetInstance().Send(Number, Target, *this, &Result);
    }
}

void CActorVehicle::SetPush(const CVector& Way, float Rate) noexcept
{
    m_Push = Way;
    m_PushRate = Rate;
}

void CActorVehicle::UpdatePush(float Frames) noexcept
{
    static constexpr float kWeakest = 0.0005f; // the square of its length: 0x140D4F020

    if (tp::K_MATH::DotProduct(m_Push, m_Push) < kWeakest)
    {
        m_Push = {};

        return;
    }

    // As far in one long step as in many short ones: retail's steps are of a frame each.
    const float Rest = std::pow(1.0f - m_PushRate, Frames);
    AddWay(m_Push * (m_PushRate > 0.0f ? (1.0f - Rest) / m_PushRate : Frames));
    m_Push = m_Push * Rest;
}

void CActorVehicle::UpdateModel(float Seconds)
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kGravity = 0.0091000004f; // metres a frame, each frame
    static constexpr float kFastestFall = -1.0f;     // metres a frame

    UpdateComing(Seconds);
    m_RageSeconds = std::max(0.0f, m_RageSeconds - Seconds);

    if (m_bBurns || m_BurnSound)
    {
        ShowBurning();
    }

    m_Runner.LastUpdate(Seconds);
    m_Steering.LastUpdate(Seconds);

    const float Frames = Seconds * kFramesPerSecond;
    UpdatePush(Frames);

    if (!IsFlying_maybe())
    {
        if (IsInAir() || m_RiseSpeed > 0.0f)
        {
            AddWay({ 0.0f, m_RiseSpeed * Frames, 0.0f });
        }

        m_RiseSpeed = std::max(m_RiseSpeed - kGravity * Frames, kFastestFall);
    }

    CActorBodyBase::UpdateModel(Seconds);
    m_HitFlags = 0;
}

void CActorVehicle::LastUpdate(float Seconds)
{
    CActorBodyBase::LastUpdate(Seconds);
    m_OwnEffects.Update(*this);
}
