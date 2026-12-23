#include "game/StateActionStripping.h"

#include <algorithm>

#include "game/ActorPlayable.h"
#include "game/CCamera.h"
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
    static constexpr float kFitRate = 0.25f; // of StateActionOpenDoor's; that it is the same here is inferred
    static constexpr float kStandsAway = 0.8f; // metres from the body: ours

    m_Player.BeginSpecial();
    CMatrix Stand = m_Player.GetMatrix();

    if (const CActor* const pBody = CActor::Find(m_Body))
    {
        const CVector Place = m_Player.GetPosition();
        const CVector Way = { pBody->GetPosition().m_X - Place.m_X, 0.0f, pBody->GetPosition().m_Z - Place.m_Z };

        if (tp::K_MATH::HasLength(Way))
        {
            const float Forward = std::max(tp::K_MATH::GetLength(Way) - kStandsAway, 0.0f);
            Stand = tp::K_MATH::MakeRotationY(CCamera::GetYawOf(Way));
            Stand.SetColumn(tp::K_MATH::kTranslationColumn, Place + tp::K_MATH::Normalize(Way) * Forward);
        }
    }

    m_Mover.Start(m_Player.GetMatrix(), Stand, kFitRate, true);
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
