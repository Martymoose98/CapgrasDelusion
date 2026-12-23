#include "game/StateActionStripping.h"

#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "game/DropItems.h"
#include "libtp/math/VectorMath.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

StateActionStripping::StateActionStripping(ActorPlayable& Player, const CActor& Body) noexcept
    : StateActionBase(Player), m_Player(Player), m_Body(Body.GetHandle())
{
}

void StateActionStripping::OnStart(void)
{
    static constexpr float kFitRate = 0.2f;    // 0x140ABEBE4
    static constexpr float kStandsAway = 1.0f; // metres from the body, on the side from which the player comes
    static constexpr float kFloorAbove = 1.5f; // 0x140ABF804
    static constexpr float kFloorDepth = 3.0f; // 0x140D4F0A0

    m_Player.BeginSpecial();

    if (const CActor* const pBody = CActor::Find(m_Body))
    {
        const CVector Place = pBody->GetPosition();
        const CVector Way = Place - m_Player.GetPosition();
        const CVector Flat = { Way.m_X, 0.0f, Way.m_Z };
        const CVector Direction = tp::K_MATH::HasLength(Flat) ? tp::K_MATH::Normalize(Flat) : CVector{ 1.0f, 0.0f, 0.0f };
        const CVector Beside = Place - Direction * kStandsAway;
        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Beside, kFloorAbove, kFloorDepth);

        CMatrix Stand = tp::K_MATH::MakeRotationY(CCamera::GetYawOf(Direction));
        Stand.SetColumn(tp::K_MATH::kTranslationColumn, Floor.m_bHit ? Floor.m_Point : Beside);
        m_Mover.Start(m_Player.GetMatrix(), Stand, kFitRate);
    }

    m_Player.PlayAction("stripping_ready");
}

void StateActionStripping::OnEnd(void) { m_Player.EndSpecial(); }

void StateActionStripping::HandleFlag(uint8_t Flag) { m_bTakes = m_bTakes || Flag == kFlag_Takes; }

void StateActionStripping::Take(void)
{
    static constexpr int32_t kDone = 28;

    m_bHasTaken = true;
    DropItems::GetInstance().Take(m_Body);

    if (CActor* const pBody = CActor::Find(m_Body))
    {
        pBody->HandleMessage({ kDone, &m_Player });
    }
}

bool StateActionStripping::Update(float Seconds)
{
    if (!m_bIsThere)
    {
        if (m_Mover.Update(Seconds))
        {
            m_Player.AddWay(m_Mover.GetPosition() - m_Player.GetPosition());
            m_Player.SetYaw(m_Mover.GetYaw());
        }

        if (m_Mover.IsGoing())
        {
            return false;
        }

        m_bIsThere = true;
        m_Player.PlayAction("stripping"); // 20: 0x140581150 (read)
    }

    // Whoever is disturbed before the hand is there has nothing.
    const bool IsOver = !m_Player.IsActionPlaying();

    if (m_bTakes && !m_bHasTaken)
    {
        Take();
    }

    return IsOver;
}

} // namespace snow
