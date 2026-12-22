#include "game/StateActionDamage.h"

#include <cmath>
#include <iterator>
#include <numbers>

#include "capgras/Log.h"
#include "game/ActionCommands.h"
#include "game/ActorActionBody.h"
#include "game/CCamera.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"
#include "game/ScriptCallbacks.h"

namespace snow
{

using tp::K_MATH::CVector;
using tp::K_MATH::DotProduct;

static constexpr int32_t kFront = 0;
static constexpr int32_t kBack = 1;
static constexpr int32_t kLeft = 2;
static constexpr int32_t kRight = 3;

static constexpr float kFramesPerSecond = 60.0f;

/** @brief 0x1412FE7F0. */
static constexpr const char* kSides[] = { "_f", "_b", "_l", "_r" };

void StateActionDamage::OnStart(void)
{
    static constexpr int32_t kDeathMessage = 210; // the map's script lets the game end

    ActionStateController& Controller = m_Actor.GetController();
    m_bDead = !m_Actor.IsAlive();

    if (m_bDead)
    {
        capgras::Log("the player has no life left");
        ScriptCallbacks::GetInstance().AnnounceMessage(kDeathMessage);
    }

    m_Actor.StopAction();
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_bMayNotJump = true;
    Controller.m_Cancel.Clear();
    Controller.StopDash();

    const tp::K_MATH::CMatrix& Place = m_Actor.GetMatrix();
    const CVector ToAttacker = m_Hit.m_Push * -1.0f;
    const float Ahead = DotProduct(Place.GetColumn(tp::K_MATH::kForwardColumn), ToAttacker);
    const float Aside = DotProduct(Place.GetColumn(0), ToAttacker); // the first axis of a body points to its left
    m_FrontOrBack = Ahead <= 0.0f ? kBack : kFront;
    m_LeftOrRight = Aside <= 0.0f ? kRight : kLeft;
    m_Side = std::fabs(Ahead) >= std::fabs(Aside) ? (Ahead < 0.0f ? kBack : kFront) : m_LeftOrRight;

    switch (m_Hit.m_Reeling)
    {
    case Reeling::Light:
    case Reeling::Middle:
    case Reeling::Heavy:
        Begin(m_bDead ? Step::Dead : Step::Reel);
        break;

    case Reeling::Thrown:
        Begin(Step::Thrown);
        break;

    case Reeling::ThrownFar:
        Begin(Step::Flung);
        break;

    case Reeling::GuardHeld:
        Begin(Step::GuardHit);
        break;

    case Reeling::GuardBroken:
        Begin(Step::GuardBreak);
        break;

    case Reeling::Dead:
        Begin(Step::Dead);
        break;

    default:
        Begin(Step::Reel);
        break;
    }
}

std::string StateActionDamage::MakeName(const char* What, int32_t Side) const
{
    return std::string(m_bDead ? "dead_" : "damage_") + What + kSides[Side];
}

void StateActionDamage::PlayInAir(const std::string& Name)
{
    static constexpr char kInAir[] = "_a"; // 0x1412FE820

    const std::string AirName = Name + kInAir;
    const bool IsInAir = m_Actor.GetAirTime() > 0.0f && m_Actor.HasAction(AirName.c_str());
    const std::string& Chosen = IsInAir ? AirName : Name;

    if (!m_Actor.PlayAction(Chosen.c_str()))
    {
        capgras::Log("the player has no action %s", Chosen.c_str());
    }
}

void StateActionDamage::TurnAlongPush(void)
{
    const bool IsFromBehind = DotProduct(m_Actor.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), m_Hit.m_Push) > 0.0f;
    m_Actor.SetYaw(CCamera::GetYawOf(m_Hit.m_Push * (IsFromBehind ? 1.0f : -1.0f)));
}

void StateActionDamage::BeginReel(void)
{
    if ((m_Hit.m_Flags & DamageFlag_Heavy) != 0)
    {
        TurnAlongPush();
        PlayInAir(MakeName("reel_l", m_FrontOrBack));

        return;
    }

    // The lighter ones have no motion for a hit from the front: it reels to a side, and stands askew. 0x140589EF0 (read).
    static constexpr float kPi = std::numbers::pi_v<float>;
    static constexpr float kTurns[] = { 0.0f, kPi, -kPi / 4.0f, kPi / 4.0f }; // 0x140C2F7A0

    const tp::K_MATH::CMatrix& Place = m_Actor.GetMatrix();
    const bool IsAgainst = DotProduct(Place.GetColumn(tp::K_MATH::kForwardColumn), m_Hit.m_Push) <= 0.0f;
    const int32_t Turn = IsAgainst ? kBack : (DotProduct(Place.GetColumn(0), m_Hit.m_Push) <= 0.0f ? kRight : kLeft);
    const char* const pWhat = (m_Hit.m_Flags & DamageFlag_Middle) != 0 ? "reel_m" : "reel_s";
    const std::string Name = MakeName(pWhat, m_FrontOrBack == kBack ? kBack : m_LeftOrRight);
    m_Actor.SetYaw(std::remainder(CCamera::GetYawOf(m_Hit.m_Push) + kTurns[Turn], 2.0f * kPi));
    PlayInAir(Name);
}

void StateActionDamage::BeginThrow(const char* What, float RiseSpeed)
{
    static constexpr float kForceWithoutGuard = 0.8f; // 0x140D4F088
    static constexpr float kSpeed = 0.3f;             // 0x140ACE430
    static constexpr float kLeastDraw = 0.35f;        // 0x140ACD6E0
    static constexpr float kMostDraw = 0.6f;          // a quarter more

    const float Force = m_Hit.m_bGuardEmpty ? kForceWithoutGuard : m_Hit.m_ThrowForce;
    m_FlySpeed = GameRandom::GetFloat(kLeastDraw, kMostDraw) * Force * kSpeed;
    m_Actor.SetRiseSpeed(RiseSpeed);

    const std::string Name = MakeName(((m_Hit.m_bGuardEmpty ? "guard_break_" : "") + std::string(What)).c_str(), m_FrontOrBack);
    TurnAlongPush();
    PlayInAir(Name);
}

void StateActionDamage::BeginGuard(void)
{
    // From behind there is a side, too.
    const int32_t Side = m_Side == kBack ? m_LeftOrRight : m_Side;
    const char* const pWhat = (m_Hit.m_Flags & DamageFlag_Heavy) != 0    ? "guard_hit_l"
                              : (m_Hit.m_Flags & DamageFlag_Middle) != 0 ? "guard_hit_m"
                                                                         : "guard_hit_s";
    PlayInAir(std::string(pWhat) + kSides[Side]);
}

void StateActionDamage::Begin(Step New)
{
    static constexpr float kThrownUp = 15.6f;   // metres in a second
    static constexpr float kFlungUp = -0.0156f; // nearly level

    m_Step = New;
    m_bHasJustBegun = true;

    switch (New)
    {
    case Step::Reel:
        BeginReel();
        break;

    case Step::Thrown:
        BeginThrow("blow", kThrownUp);
        break;

    case Step::Caught:
        PlayInAir(MakeName("blow_cancel", m_FrontOrBack));
        break;

    case Step::CaughtLand:
        PlayInAir(MakeName("blow_cancel_land", m_FrontOrBack));
        break;

    case Step::Down:
        PlayInAir(MakeName("blow_down", m_FrontOrBack));
        break;

    case Step::DownCaught:
        PlayInAir(MakeName("blow_down_cancel", m_FrontOrBack));
        break;

    case Step::StandUp:
        PlayInAir(MakeName("blow_down_standup", m_FrontOrBack));
        break;

    case Step::Flung:
        BeginThrow("hblow", kFlungUp);
        break;

    case Step::FlungCaught:
        PlayInAir(MakeName("hblow_cancel", m_FrontOrBack));
        break;

    case Step::FlungDown:
        PlayInAir(MakeName("hblow_down", m_FrontOrBack));
        break;

    case Step::FlungDownCaught:
        PlayInAir(MakeName("hblow_down_cancel", m_FrontOrBack));
        break;

    case Step::FlungStandUp:
        PlayInAir(MakeName("hblow_down_standup", m_FrontOrBack));
        break;

    case Step::Clash:
        PlayInAir(MakeName("hblow_clash_down", m_FrontOrBack));
        break;

    case Step::ClashStandUp:
        PlayInAir(MakeName("hblow_clash_down_standup", m_FrontOrBack));
        break;

    case Step::GuardHit:
        BeginGuard();
        break;

    case Step::GuardBreak:
        PlayInAir("guard_break_f");
        break;

    case Step::Dead:
        PlayInAir(std::string("dead") + kSides[m_FrontOrBack]);
        break;
    }
}

bool StateActionDamage::CatchesItself(uint8_t From, uint8_t Until)
{
    static constexpr int32_t kByItself = 1; // m_Value of the flag

    if (m_bDead)
    {
        return false;
    }

    if (m_Actor.HasFlag(Until))
    {
        m_Actor.LowerFlag(From);
        m_Actor.LowerFlag(Until);
    }

    const command::RaiseFlag* const pFlag = m_Actor.GetFlag(From);

    if (pFlag == nullptr)
    {
        return false;
    }

    return pFlag->m_Value == kByItself || m_Actor.IsJumpPressed() || m_Actor.GetWishButton(Wish::Guard).m_bPressed ||
           m_Actor.GetWishButton(Wish::Dodge).m_bPressed;
}

bool StateActionDamage::HasClashed(void) const noexcept
{
    return m_Actor.IsAtWall();
}

void StateActionDamage::Fly(float Seconds)
{
    m_Actor.AddWay(m_Hit.m_Push * (m_FlySpeed * Seconds * kFramesPerSecond));
}

bool StateActionDamage::Update(float Seconds)
{
    using Flags = command::RaiseFlag;

    const bool IsFirstFrame = m_bHasJustBegun;
    const bool IsOnGround = m_Actor.HasLanded() || m_Actor.GetAirTime() <= 0.0f;
    const bool IsOver = !m_Actor.IsActionPlaying();
    m_bHasJustBegun = false;

    switch (m_Step)
    {
    case Step::Thrown:
        if (IsFirstFrame)
        {
            break;
        }

        if (CatchesItself(Flags::Flag_MayCatchItself, Flags::Flag_NoLongerCatchesItself))
        {
            Begin(Step::Caught);
        }
        else if (IsOnGround)
        {
            Begin(Step::Down);
        }
        else
        {
            Fly(Seconds);
        }

        break;

    case Step::Caught:
        if (IsOnGround)
        {
            Begin(Step::CaughtLand);
        }

        break;

    case Step::Down:
    case Step::FlungDown:
        if (CatchesItself(Flags::Flag_MayRollOver, Flags::Flag_NoLongerRollsOver))
        {
            Begin(m_Step == Step::Down ? Step::DownCaught : Step::FlungDownCaught);
        }
        else if (IsOver && !m_bDead)
        {
            Begin(m_Step == Step::Down ? Step::StandUp : Step::FlungStandUp);
        }

        break;

    case Step::Flung:
        if (CatchesItself(Flags::Flag_MayCatchItself, Flags::Flag_NoLongerCatchesItself))
        {
            Begin(Step::FlungCaught);
        }
        else if (IsOver)
        {
            Begin(Step::FlungDown);
        }
        else if (HasClashed())
        {
            Begin(Step::Clash);
        }
        else
        {
            Fly(Seconds);
        }

        break;

    case Step::Clash:
        if (IsOver && !m_bDead)
        {
            Begin(Step::ClashStandUp);
        }

        break;

    default:
        return IsOver;
    }

    return false;
}

} // namespace snow
