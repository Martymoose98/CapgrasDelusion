#include "game/CActorEagle.h"

#include <iterator>

#include "game/ActorPlayable.h"
#include "game/CAudioMan.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"

using tp::K_MATH::CVector;

/** @brief On the ground, and along z for who looks straight up. */
static CVector GetFlatAhead(const CActor& Who) noexcept
{
    CVector Ahead = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Ahead.m_Y = 0.0f;

    return tp::K_MATH::GetLength(Ahead) > 0.0f ? tp::K_MATH::GetDirection(Ahead) : CVector{ 0.0f, 0.0f, 1.0f };
}

/** @brief How many times it plays the motion for flying straight on before it does something else: 2 to 4. */
static int32_t ChooseBeats(void) noexcept
{
    static constexpr int32_t kLeast = 2;
    static constexpr int32_t kChoices = 3;

    return kLeast + GameRandom::Get() % kChoices;
}

/** @brief And for how many seconds the other one. */
static float ChooseGlide(void) noexcept
{
    static constexpr float kLeast = 2.0f;
    static constexpr float kMost = 4.0f;

    return GameRandom::GetFloat(kLeast, kMost);
}

/** @brief Whether something happens in this frame that happens once in so many seconds, on average. */
static bool HappensEach(float Average, float Seconds) noexcept { return GameRandom::GetShare() * Average <= Seconds; }

/** @brief Sits, and looks about now and then. Class name from RTTI (vtable 0x140B14120). */
class CStateWait_Eagle final : public CState<CActorEagle>
{
public:
    /** @brief 0x1403049B0 (read). */
    void Enter(CActorEagle& Who) override
    {
        Who.SetFlying(false);
        Sit(Who, BirdMotion::Sit);
    }

    /** @brief 0x1403043A0 (read). */
    bool Execute(CActorEagle& Who, float Seconds) override;

private:
    static void Sit(CActorEagle& Who, BirdMotion Motion)
    {
        Who.GetSteering().Stop();
        Who.GetRunner().Stand(true);
        Who.GetRunner().StopTurning();
        Who.PlayBird(Motion, {});
    }
};

/** @brief Flies: straight on, a curve, straight on. Class name from RTTI (vtable 0x140B14158). */
class CStateFly_Eagle final : public CState<CActorEagle>
{
public:
    /** @brief 0x140304610 (read). */
    void Enter(CActorEagle& Who) override;

    /** @brief 0x140303F50 (read). */
    bool Execute(CActorEagle& Who, float Seconds) override;

    /** @brief 0x140304A10 (read). */
    bool HandleMessage(CActorEagle& Who, const StateMessage& Message) override;

private:
    int32_t m_Beats = 0;        // +0x28
    bool m_bIsInCurve = false;  // retail keeps the number of the line where it goes on, +0x38
};

/** @brief Off the ground and away. Class name from RTTI (vtable 0x140B73EB8). */
class CStateFlyAway_Eagle final : public CState<CActorEagle>
{
public:
    /** @brief 0x140304510 (read). */
    void Enter(CActorEagle& Who) override;

    /** @brief 0x140303C40 (read). */
    bool Execute(CActorEagle& Who, float Seconds) override;

private:
    static void Rise(CActorEagle& Who);
    void PlayWings(CActorEagle& Who, float Seconds);

    bool m_bIsRising = false; // retail: the number of the line, +0x30
    float m_Height = 0.0f;    // +0x58
    float m_LastFrame = 0.0f;
};

/** @brief Back to where it belongs. Class name from RTTI (vtable 0x140B73EF0). */
class CStateReturnArea_Eagle final : public CState<CActorEagle>
{
public:
    explicit CStateReturnArea_Eagle(float TimeLimit) noexcept : m_TimeLimit(TimeLimit) {}

    /** @brief 0x140304750 (read). */
    void Enter(CActorEagle& Who) override;

    /** @brief 0x1403041B0 (read). */
    bool Execute(CActorEagle& Who, float Seconds) override;

private:
    /** @brief There, on the same height. */
    static CVector GetWay(const CActorEagle& Who, const CVector& Goal) noexcept
    {
        const CVector Place = Who.GetPosition();

        return { Goal.m_X - Place.m_X, 0.0f, Goal.m_Z - Place.m_Z };
    }

    void FlyThere(CActorEagle& Who, BirdMotion Motion) const;

    float m_TimeLimit;    // +0x18
    CVector m_Goal;       // +0x30
    float m_Glide = 0.0f; // +0x40, seconds
    int32_t m_Beats = 0;  // +0x44
};

// ---- the bird ----------------------------------------------------------------------------------------------------------

CActorEagle::CActorEagle(void) : m_States(*this)
{
    static constexpr float kSize = 0.15f; // +0x14B0, +0x14B4 and +0x15080
    static constexpr float kWaist = 0.3f; // 0x140ADDC50

    SetKind(Kind_Person); // the fifth bit, out of its row in "common_npc_base"
    m_Radius = kSize;
    m_HitRadius = kSize;
    m_WaistOffset = { 0.0f, kWaist, 0.0f };
}

void CActorEagle::Begin(void)
{
    static constexpr float kGroundAbove = 1.0f;
    static constexpr float kGroundBelow = 5.0f; // 0x140AC24D0

    m_Start = GetPosition();
    GetMotion().UseSizes(); // 261: 0x14019FC60 (read)

    if (CollisionWorld::GetInstance().CheckFloor(m_Start, kGroundAbove, kGroundBelow).m_bHit)
    {
        m_States.Change<CStateWait_Eagle>();
    }
    else
    {
        m_States.Change<CStateFly_Eagle>();
    }
}

bool CActorEagle::ExecuteFourth(float Seconds)
{
    m_States.Execute(Seconds);

    return CActorVehicle::ExecuteFourth(Seconds);
}

void CActorEagle::UpdateModel(float Seconds)
{
    m_States.LastUpdate(Seconds);
    CActorVehicle::UpdateModel(Seconds);
}

bool CActorEagle::HandleStateMessage(const StateMessage& Message) { return m_States.HandleMessage(Message); }

tp::K_MATH::CMatrix CActorEagle::GetModelPlace(void) const noexcept
{
    return CActorVehicle::GetModelPlace() * tp::K_MATH::MakeRotationZ(GetRunner().GetLeanAngle());
}

bool CActorEagle::PlayBird(BirdMotion Motion, const MotionWish& Wish)
{
    static constexpr const char* kNames[] = {
        "_01_stay^lo_01", "_01_stay^lo_02", "_01_walk^lo_01", "_01_walk^lo_02", "_01_dash^lo_01",
        "_01_dash^lo_02", "_02_fly^s_01",   "_02_fly^s_02",   "_02_fly^lo_01",  "_02_fly^lo_02",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(BirdMotion::FlyOther) + 1);

    m_Motion = Motion;

    return GetMotion().IsCreated() && PlayIndex(GetMotion().Find(kNames[static_cast<size_t>(Motion)]), Wish);
}

bool CActorEagle::IsFrightened(void) const
{
    static constexpr float kHears = 10.0f; // metres, out of its row in "common_npc_base"

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    return pPlayer != nullptr && tp::K_MATH::GetLength(pPlayer->GetPosition() - GetPosition()) <= kHears &&
           tp::K_MATH::GetLength(pPlayer->GetLastWay()) > 0.0f;
}

// ---- what it does ------------------------------------------------------------------------------------------------------

bool CStateWait_Eagle::Execute(CActorEagle& Who, float Seconds)
{
    static constexpr float kThinksEach = 180.0f;   // seconds, on average
    static constexpr float kLooksAboutShare = 0.3f; // of those times

    if (Who.IsFrightened())
    {
        Who.GetStates().Change<CStateFlyAway_Eagle>();

        return true;
    }

    if (Who.GetBirdMotion() == BirdMotion::Sit)
    {
        if (HappensEach(kThinksEach, Seconds) && GameRandom::GetShare() <= kLooksAboutShare)
        {
            Sit(Who, BirdMotion::SitOther);
        }
    }
    else if (Who.HasMotionEnded())
    {
        Sit(Who, BirdMotion::Sit);
    }

    return false;
}

void CStateFly_Eagle::Enter(CActorEagle& Who)
{
    Who.SetFlying(true);
    Who.SetInWay(false);
    Who.GetSteering().Change<CSteeringFlyDirection_Bird>(GetFlatAhead(Who), BirdMotion::FlyOther);
    m_Beats = ChooseBeats();
    m_bIsInCurve = false;
}

bool CStateFly_Eagle::Execute(CActorEagle& Who, float /*Seconds*/)
{
    static constexpr float kMostLean = 0.5f;

    if (m_bIsInCurve)
    {
        if (Who.GetSteering().IsDone())
        {
            Enter(Who);
        }
    }
    else if (m_Beats > 0)
    {
        m_Beats -= Who.HasMotionEnded() ? 1 : 0;
    }
    else
    {
        auto& Curve = Who.GetSteering().Change<CSteeringFlyRoll_Bird>(GameRandom::GetFloat(-kMostLean, kMostLean), BirdMotion::Fly);
        Curve.m_TimeLimit = ChooseGlide();
        m_bIsInCurve = true;
    }

    return false;
}

bool CStateFly_Eagle::HandleMessage(CActorEagle& Who, const StateMessage& Message)
{
    static constexpr float kLeastSeconds = 15.0f;
    static constexpr float kMostSeconds = 20.0f;

    if (Message.m_Number == StateMessage::kOutside)
    {
        Who.GetStates().Change<CStateReturnArea_Eagle>(GameRandom::GetFloat(kLeastSeconds, kMostSeconds));
    }

    return false;
}

void CStateFlyAway_Eagle::Enter(CActorEagle& Who)
{
    static constexpr float kLeastHeight = 40.0f; // 0x140AE9F88
    static constexpr float kMostHeight = 75.0f;

    Who.SetFlying(true);
    Who.SetInWay(false);
    Who.GetSteering().Stop();
    Who.GetRunner().GoByMotion(1.0f, false);
    Who.GetRunner().StopTurning();
    Who.PlayBird(BirdMotion::FlyOff, { .m_bLoops = false });
    m_Height = Who.GetPosition().m_Y + GameRandom::GetFloat(kLeastHeight, kMostHeight);
}

bool CStateFlyAway_Eagle::Execute(CActorEagle& Who, float Seconds)
{
    if (!m_bIsRising)
    {
        m_bIsRising = Who.HasMotionEnded();

        if (m_bIsRising)
        {
            Rise(Who);
        }
        else
        {
            PlayWings(Who, Seconds);
        }

        return false;
    }

    if (Who.GetPosition().m_Y <= m_Height)
    {
        return false;
    }

    Who.GetStates().Change<CStateFly_Eagle>();

    return true;
}

void CStateFlyAway_Eagle::Rise(CActorEagle& Who)
{
    static constexpr float kLeastSlope = 0.35f; // 0x140ACD6E0
    static constexpr float kMostSlope = 0.5f;
    static constexpr float kTurnRate = 0.5f;
    static constexpr float kMotionSpeed = 2.0f;
    static constexpr float kMostSeconds = 10.0f;

    CVector Up = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Up.m_Y = GameRandom::GetFloat(kLeastSlope, kMostSlope);

    auto& Way = Who.GetSteering().Change<CSteeringFlyDirection_Bird>(tp::K_MATH::GetDirection(Up), BirdMotion::FlyOther);
    Way.m_bIsFast = true;
    Way.m_TurnRate = kTurnRate;
    Way.m_MotionSpeed = kMotionSpeed;
    Way.m_TimeLimit = kMostSeconds;
}

/** @brief The sounds of getting off the ground: one of its own, and beats of its wings now and then. */
void CStateFlyAway_Eagle::PlayWings(CActorEagle& Who, float Seconds)
{
    static constexpr uint32_t kOffSound = 9115;
    static constexpr uint32_t kWingSound = 5022;
    static constexpr float kOffFrame = 95.0f;       // 0x140ACF158
    static constexpr float kFirstWingFrame = 100.0f; // 0x140D4F0B8
    static constexpr float kLastWingFrame = 165.0f;  // 0x140B18548
    static constexpr float kWingEach = 1.0f / 15.0f; // second, on average

    const float Frame = Who.GetMotionFrame();
    const CVector Place = Who.GetPosition();

    if (m_LastFrame < kOffFrame && Frame >= kOffFrame)
    {
        CAudioMan::GetInstance().PlaySe(kOffSound, &Place);
    }
    else if (Frame >= kFirstWingFrame && Frame <= kLastWingFrame && HappensEach(kWingEach, Seconds))
    {
        CAudioMan::GetInstance().PlaySe(kWingSound, &Place);
    }

    m_LastFrame = Frame;
}

void CStateReturnArea_Eagle::FlyThere(CActorEagle& Who, BirdMotion Motion) const
{
    const CVector Way = GetWay(Who, m_Goal);
    const CVector Direction = tp::K_MATH::GetLength(Way) > 0.0f ? tp::K_MATH::GetDirection(Way) : CVector{ 0.0f, 0.0f, 1.0f };
    Who.GetSteering().Change<CSteeringFlyDirection_Bird>(Direction, Motion);
}

void CStateReturnArea_Eagle::Enter(CActorEagle& Who)
{
    static constexpr float kNear = 1.0f;       // metre
    static constexpr float kMostAside = 0.4f; // of the way

    m_Goal = Who.GetHome(Who.GetStart());

    if (const float Length = tp::K_MATH::GetLength(GetWay(Who, m_Goal)); Length > kNear)
    {
        CVector Aside = GameRandom::GetDirection();
        Aside.m_Y = 0.0f;
        Aside = tp::K_MATH::GetDirection(Aside);

        m_Goal.m_Y = Who.GetPosition().m_Y;
        m_Goal = m_Goal + Aside * (GameRandom::GetFloat(0.0f, kMostAside) * Length);
    }

    FlyThere(Who, BirdMotion::FlyOther);
    m_Glide = 0.0f;
    m_Beats = ChooseBeats();
}

bool CStateReturnArea_Eagle::Execute(CActorEagle& Who, float Seconds)
{
    static constexpr float kNear = 1.0f; // metre

    if (GetTime() >= m_TimeLimit || tp::K_MATH::GetLength(GetWay(Who, Who.GetHome(Who.GetStart()))) <= kNear)
    {
        Who.GetStates().Change<CStateFly_Eagle>();

        return false;
    }

    m_Glide -= m_Glide > 0.0f ? Seconds : 0.0f;

    if (Who.GetBirdMotion() == BirdMotion::Fly)
    {
        if (m_Glide <= 0.0f)
        {
            FlyThere(Who, BirdMotion::FlyOther);
            m_Beats = ChooseBeats();
        }
    }
    else if (Who.HasMotionEnded())
    {
        if (m_Beats > 0)
        {
            --m_Beats;
        }
        else
        {
            FlyThere(Who, BirdMotion::Fly);
            m_Glide = ChooseGlide();
        }
    }

    return false;
}
