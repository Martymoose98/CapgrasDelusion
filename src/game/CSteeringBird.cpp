#include "game/CSteeringBird.h"

#include "game/CActorEagle.h"

/** @brief Only birds have these steerings, and of the birds only the eagle is built. */
static void Play(CActorVehicle& Who, BirdMotion Motion, const CSteeringState& How)
{
    static_cast<CActorEagle&>(Who).PlayBird(Motion, { .m_Speed = How.m_MotionSpeed, .m_BlendSeconds = How.m_BlendSeconds,
                                                      .m_bAnew = How.m_bAtOnce });
}

void CSteeringFlyDirection_Bird::Enter(CActorVehicle& Who)
{
    Play(Who, m_Motion, *this);
    Who.GetRunner().GoAhead(m_bIsFast, m_GoRate, false);
    Who.GetRunner().TurnTo(m_Direction, m_TurnRate, false);
}

bool CSteeringFlyDirection_Bird::Execute(CActorVehicle& /*Who*/, float /*Seconds*/) { return IsTimeOver(); }

void CSteeringFlyRoll_Bird::Enter(CActorVehicle& Who)
{
    Play(Who, m_Motion, *this);
    Who.GetRunner().GoAhead(false, m_GoRate, false);
    Who.GetRunner().TurnRound(m_Lean, 1.0f);
}

bool CSteeringFlyRoll_Bird::Execute(CActorVehicle& /*Who*/, float /*Seconds*/) { return IsTimeOver(); }
