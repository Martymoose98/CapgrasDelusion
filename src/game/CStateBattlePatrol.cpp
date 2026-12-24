#include "game/CStateBattlePatrol.h"

#include <numbers>

#include "game/BattleSense.h"
#include "game/CActorVehicle.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/StateMessages.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

static CVector GetAhead(const CActorVehicle& Who) noexcept { return Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn); }

/** @brief From one to the other over the ground, of the length 1, or none if they are in one place. */
static CVector GetFlatWay(const CActor& From, const CActor& To) noexcept
{
    CVector Way = To.GetPosition() - From.GetPosition();
    Way.m_Y = 0.0f;

    return tp::K_MATH::HasLength(Way) ? tp::K_MATH::Normalize(Way) : CVector{};
}

void CStateBattlePatrol_Human::Enter(CActorVehicle& Who)
{
    static constexpr Range kPart = { 0.6f, 0.8f };
    static constexpr float kFarther = 5.0f; // whoever does nothing notices others from farther away

    m_NearDistance = Who.GetNearDistance();
    Who.SetNearDistance(m_NearDistance * kFarther);

    m_Eagerness = BattleSense::GetEagerness(Who);
    Begin(Who, kPart.Draw() * m_Eagerness < BattleSense::DrawPercent() ? Deed::Stand : Deed::Wander);
}

void CStateBattlePatrol_Human::Exit(CActorVehicle& Who)
{
    Who.SetNearDistance(m_NearDistance);
    Who.GetSteering().Stop();
}

void CStateBattlePatrol_Human::Begin(CActorVehicle& Who, Deed New, const CVector& Way)
{
    static constexpr Range kStandSeconds = { 2.0f, 5.0f };
    static constexpr Range kLookSeconds = { 3.0f, 5.0f };
    static constexpr Range kNoticeSeconds = { 1.0f, 3.0f };
    static constexpr Range kWanderSeconds = { 3.0f, 10.0f };
    static constexpr float kNoticeNearSeconds = 1.0f;
    static constexpr float kTurnBackSeconds = 3.0f;
    static constexpr float kAhead = 5.0f;   // metres, a place to look at
    static constexpr float kExactly = 0.1f; // radians
    static constexpr float kRoughly = 0.7f;

    CStateMachine<CActorVehicle>& Steering = Who.GetSteering();
    m_Deed = New;

    switch (New)
    {
    case Deed::Stand:
        Steering.Change<CSteeringStay_Human>().m_TimeLimit = kStandSeconds.Draw();
        break;

    case Deed::LookAway:
    {
        auto& Look = Steering.Change<CSteeringLook_Human>(Who.GetPosition() + Way * kAhead);
        Look.m_TimeLimit = kLookSeconds.Draw();
        Look.m_NearEnough = kExactly;
        break;
    }

    case Deed::Notice:
    {
        const CActor* const pTarget = Who.FindTarget();

        if (pTarget == nullptr)
        {
            Begin(Who, Deed::Stand);

            return;
        }

        // Retail also calls those of its group here (message 0x3B, 0x14019BFA0), but nobody listens to that (measured).
        const bool IsNear = BattleSense::GetDistance(Who, *pTarget) <= Who.GetNumbers().GetFarDistance() / 2.0f;
        auto& Look = Steering.Change<CSteeringLook_Human>(*pTarget);
        Look.m_TimeLimit = IsNear ? kNoticeNearSeconds : kNoticeSeconds.Draw();
        Look.m_NearEnough = IsNear ? kRoughly : kExactly;
        break;
    }

    case Deed::TurnBack:
        Steering.Change<CSteeringAvoid_Human>(Way).m_TimeLimit = kTurnBackSeconds;
        break;

    case Deed::Wander:
        Steering.Change<CSteeringWander_Human>().m_TimeLimit = kWanderSeconds.Draw();
        break;
    }
}

CVector CStateBattlePatrol_Human::FindWayBack(CActorVehicle& Who)
{
    // Three feelers from its shins: straight ahead, and shorter ones to the left and right.
    static constexpr float kEighthTurn = std::numbers::pi_v<float> / 4.0f;
    static constexpr float kDepth = 2.0f; // of the floor below the end of a feeler
    static constexpr uint32_t kGroups =
        ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
    static constexpr struct
    {
        float m_Radii;
        float m_Angle;
    } kFeelers[] = { { 3.0f, 0.0f }, { 1.5f, kEighthTurn }, { 1.5f, -kEighthTurn } };

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector From = Who.GetShin();
    const CVector Ahead = GetAhead(Who);
    CVector Back;
    Who.SetCollisionEnabled(false);

    for (const auto& Feeler : kFeelers)
    {
        const CVector Way = tp::K_MATH::Transform(tp::K_MATH::MakeRotationY(Feeler.m_Angle), Ahead);
        const float Length = Feeler.m_Radii * Who.GetRadius();

        // From a wall it bounces off like a ball.
        if (const CollisionHit Wall = World.CheckRay(From, Way, Length, kGroups); Wall.m_bHit)
        {
            Back = Way - Wall.m_Normal * (2.0f * tp::K_MATH::DotProduct(Way, Wall.m_Normal));
            Back.m_Y = 0.0f;
            break;
        }

        // Before an edge it turns round, or away from the side where that is.
        if (!Who.IsFlying_maybe() && !World.CheckFloor(From + Way * Length, Who.GetRadius(), kDepth).m_bHit)
        {
            Back = Feeler.m_Angle == 0.0f ? Ahead * -1.0f : tp::K_MATH::Transform(tp::K_MATH::MakeRotationY(-Feeler.m_Angle), Ahead);
            break;
        }
    }

    Who.SetCollisionEnabled(true);

    return tp::K_MATH::HasLength(Back) ? tp::K_MATH::Normalize(Back) : CVector{};
}

bool CStateBattlePatrol_Human::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kLooksEvery = 12.0f; // seconds
    static constexpr float kFarther = 2.0f;     // than otherwise

    if (m_Deed != Deed::Notice && Who.FindTarget() != nullptr)
    {
        return true;
    }

    if (BattleSense::HappensWithin(kLooksEvery, Seconds))
    {
        if (const CActor* const pSeen = m_Deed != Deed::Notice ? Who.FindInSight(kFarther) : nullptr)
        {
            Who.SetTarget(*pSeen);
            Begin(Who, Deed::Notice);

            return false;
        }

        if (const CVector Back = m_Deed != Deed::TurnBack ? FindWayBack(Who) : CVector{}; tp::K_MATH::HasLength(Back))
        {
            Begin(Who, Deed::TurnBack, Back);

            return false;
        }
    }

    if (!Who.GetSteering().IsDone())
    {
        return false;
    }

    if (m_Deed == Deed::Notice)
    {
        return true;
    }

    Begin(Who, m_Deed == Deed::Wander && m_Eagerness < BattleSense::DrawPercent() ? Deed::Stand : Deed::Wander);

    return false;
}

void CStateBattlePatrol_Human::OnNear(CActorVehicle& Who, const CActor& Other)
{
    static constexpr float kRadii = 3.0f;

    if (!Other.IsAlive() || m_Deed == Deed::Notice || Who.FindTarget() != nullptr)
    {
        return;
    }

    if ((Who.GetTargets() & Other.GetKind()) != 0)
    {
        Who.SetTarget(Other);
        Begin(Who, Deed::Notice);

        return;
    }

    // One of its own kind right ahead: it turns to the side where they are, and passes behind them.
    const CVector Place = Other.GetPosition();

    if (m_Deed == Deed::TurnBack || BattleSense::GetQuarter(Who, Place) != BattleSense::Quarter::Ahead ||
        BattleSense::GetDistance(Who, Other) > Who.GetRadius() * kRadii)
    {
        return;
    }

    const CVector Left = Who.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    Begin(Who, Deed::TurnBack, BattleSense::IsToLeft(Who, Place) ? Left : Left * -1.0f);
}

bool CStateBattlePatrol_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    const CActor* const pFrom = CActor::Find(Message.m_From);

    if (pFrom == nullptr)
    {
        return false;
    }

    if (Message.m_Number == StateMessage::kNear)
    {
        OnNear(Who, *pFrom);
    }
    else if (Message.m_Number == StateMessage::kTouched && m_Deed != Deed::TurnBack)
    {
        if (const CVector Way = GetFlatWay(*pFrom, Who); tp::K_MATH::HasLength(Way))
        {
            Begin(Who, Deed::LookAway, Way);
        }
    }

    return false;
}
