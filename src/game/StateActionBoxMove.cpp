#include "game/StateActionBoxMove.h"

#include "game/ActorPlayable.h"
#include "game/CActorBox.h"
#include "libtp/math/VectorMath.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

StateActionBoxMove::StateActionBoxMove(ActorPlayable& Player, const CActorBox& Box, const CMatrix& Stand) noexcept
    : StateActionBase(Player), m_Player(Player), m_Box(Box.GetHandle()), m_Stand(Stand)
{
}

CActorBox* StateActionBoxMove::FindBox(void) const noexcept { return dynamic_cast<CActorBox*>(CActor::Find(m_Box)); }

void StateActionBoxMove::OnStart(void)
{
    static constexpr float kFitRate = 0.2f;

    m_Player.BeginSpecial();
    m_Player.SetCollidesWithLevel(false);
    m_Player.SetSolid(false);
    m_Player.SetRootWayRate(1.0f, true);
    m_Player.SetRootTurnRate(1.0f);

    if (CActorBox* const pBox = FindBox())
    {
        pBox->SetHeld(true);
    }

    CMatrix Stand = m_Stand;
    CVector Place = Stand.GetColumn(tp::K_MATH::kTranslationColumn);
    Place.m_Y = m_Player.GetPosition().m_Y;
    Stand.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    m_Mover.Start(m_Player.GetMatrix(), Stand, kFitRate);
    Begin(Step::TakesHold);
}

void StateActionBoxMove::OnEnd(void)
{
    m_Player.SetCollidesWithLevel(true);
    m_Player.SetSolid(true);
    m_Player.EndSpecial();

    if (CActorBox* const pBox = FindBox())
    {
        pBox->SetHeld(false);
    }
}

void StateActionBoxMove::HandleFlag(uint8_t Flag)
{
    static constexpr uint8_t kFlag_Scrapes = 132;
    static constexpr uint8_t kFlag_Rests = 133;

    if (CActorBox* const pBox = FindBox(); pBox != nullptr && (Flag == kFlag_Scrapes || Flag == kFlag_Rests))
    {
        pBox->SetScraping(Flag == kFlag_Scrapes);
    }
}

StateActionBoxMove::Wants StateActionBoxMove::ReadHands(void) const noexcept
{
    const CVector& Stick = m_Player.GetStick();

    if (!m_Player.GetHands().m_bUseHeld || !tp::K_MATH::HasLength(Stick))
    {
        return Wants::Nothing;
    }

    const CVector Ahead = m_Player.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);

    return tp::K_MATH::DotProduct(Stick, Ahead) > 0.0f ? Wants::Push : Wants::Pull;
}

bool StateActionBoxMove::BeginMetre(bool IsPushed, bool IsFirst)
{
    static constexpr float kMetre = 1.0f;

    CActorBox* const pBox = FindBox();

    if (pBox == nullptr || !pBox->BeginStep(m_Player, IsPushed, IsFirst))
    {
        return false;
    }

    const CVector Way = m_Player.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * (IsPushed ? kMetre : -kMetre);
    m_PlayerEnd = m_Player.GetPosition() + Way;
    m_BoxEnd = pBox->GetPosition() + Way;

    return true;
}

void StateActionBoxMove::Begin(Step New)
{
    const Step Before = m_Step;
    m_Step = New;
    m_bBoxGoesAlong = false;

    switch (New)
    {
    case Step::TakesHold:
        m_Player.PlayAction("box_stay_begin");
        break;

    case Step::Holds:
        m_Player.PlayAction("box_stay");
        break;

    case Step::LetsGo:
        m_Player.SetCollidesWithLevel(true);
        m_Player.SetSolid(true);
        m_Player.PlayAction("box_stay_end");
        break;

    case Step::BeginsToPush:
    case Step::BeginsToPull:
        if (const bool IsPushed = New == Step::BeginsToPush; BeginMetre(IsPushed, true))
        {
            m_Player.PlayAction(IsPushed ? "box_push_begin" : "box_pull_begin");
            m_bBoxGoesAlong = true;
        }
        else if (m_Step = Step::Holds; Before != Step::Holds)
        {
            Begin(Step::Holds);
        }

        break;

    case Step::Pushes:
    case Step::Pulls:
        if (const bool IsPushed = New == Step::Pushes; BeginMetre(IsPushed, false))
        {
            m_Player.PlayAction(IsPushed ? "box_push_01" : "box_pull_01");
            m_bBoxGoesAlong = true;
        }
        else
        {
            Begin(IsPushed ? Step::EndsPush : Step::EndsPull);
        }

        break;

    case Step::EndsPush:
        m_Player.PlayAction("box_push_01_end");
        break;

    case Step::EndsPull:
        m_Player.PlayAction("box_pull_01_end");
        break;
    }
}

bool StateActionBoxMove::Update(float Seconds)
{
    if (m_Mover.Update(Seconds))
    {
        m_Player.AddWay(m_Mover.GetPosition() - m_Player.GetPosition());
        m_Player.SetYaw(m_Mover.GetYaw());
    }

    CActorBox* const pBox = FindBox();
    const bool IsOver = !m_Player.IsActionPlaying();
    const Wants Hands = ReadHands();

    switch (m_Step)
    {
    case Step::TakesHold:
    case Step::EndsPush:
    case Step::EndsPull:
        if (!m_Mover.IsGoing() && IsOver)
        {
            Begin(pBox != nullptr ? Step::Holds : Step::LetsGo);
        }

        return false;

    case Step::Holds:
        if (!m_Player.GetHands().m_bUseHeld || pBox == nullptr)
        {
            Begin(Step::LetsGo);
        }
        else if (Hands != Wants::Nothing)
        {
            Begin(Hands == Wants::Push ? Step::BeginsToPush : Step::BeginsToPull);
        }

        return false;

    case Step::LetsGo:
        return IsOver;

    default:
        break;
    }

    if (s_bKeepsFromHits)
    {
        static constexpr float kNextMoment = 0.1f; // 0x140D4F044, seconds

        m_Player.SetUnhittableTime(kNextMoment);
    }

    if (!IsOver)
    {
        return false;
    }

    // However exact the motion is: it was a metre.
    m_Player.SetPosition(m_PlayerEnd);

    if (pBox != nullptr)
    {
        pBox->SetPosition(m_BoxEnd);
    }

    if (m_Step == Step::BeginsToPush || m_Step == Step::Pushes)
    {
        Begin(Hands == Wants::Push ? Step::Pushes : Step::EndsPush);
    }
    else
    {
        Begin(Hands == Wants::Pull ? Step::Pulls : Step::EndsPull);
    }

    return false;
}

void StateActionBoxMove::LastUpdate(float /*Seconds*/)
{
    static constexpr float kHandsAreThere = 27.0f; // frames, for the two grown men
    static constexpr int32_t kFirstMan = 1;
    static constexpr int32_t kLastMan = 2;
    static constexpr float kLargeHalf = 1.0f;

    CActorBox* const pBox = FindBox();

    if (!m_bBoxGoesAlong || pBox == nullptr)
    {
        return;
    }

    const int32_t Number = m_Player.GetPlayerNumber();

    if (Number >= kFirstMan && Number <= kLastMan && m_Step == Step::BeginsToPush &&
        m_Player.GetMotionWork().GetFrame() < kHandsAreThere)
    {
        return;
    }

    // The motions are made for the large one; the middle of a small one is nearer.
    const CVector Bone = m_Player.GetBonePlace(m_Player.FindBone("LeftWeapon")).GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Ahead = m_Player.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Place = Bone - Ahead * (kLargeHalf - pBox->GetHalfEdge());
    pBox->SetPosition({ Place.m_X, pBox->GetPosition().m_Y, Place.m_Z });
}

} // namespace snow
