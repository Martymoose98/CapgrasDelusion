#include "game/StateActionOpenDoor.h"

#include <cmath>
#include <string>

#include "game/ActorPlayable.h"
#include "game/CActorDoor.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "game/CSnowCamera.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kUnhittable = 0.1f; // seconds, anew in each frame
static constexpr float kFloorAbove = 1.0f;
static constexpr float kFloorDepth = 2.0f;

bool StateActionOpenDoor::s_bShort = false;

StateActionOpenDoor::StateActionOpenDoor(ActorPlayable& Player, const CActorDoor& Door) noexcept
    : StateActionBase(Player), m_Player(Player), m_Leaves(Door.HasTwoLeaves() ? 1 : 0), m_Side(Door.GetSide()), m_Door(Door.GetHandle()),
      m_Stand(Player.GetMatrix())
{
}

CActorDoor* StateActionOpenDoor::FindDoor(void) const noexcept { return dynamic_cast<CActorDoor*>(CActor::Find(m_Door)); }

void StateActionOpenDoor::SetInWorld(bool Value) noexcept
{
    m_Player.SetCollidesWithLevel(Value);
    m_Player.SetSolid(Value);
}

void StateActionOpenDoor::OnStart(void)
{
    static constexpr float kFitRate = 0.25f;

    m_Player.BeginSpecial();
    m_Player.SetUnhittableTime(kUnhittable);
    SetInWorld(false);

    if (const CActorDoor* const pDoor = FindDoor())
    {
        m_Stand = pDoor->GetStandPlace(m_Side);

        const CVector Place = m_Stand.GetColumn(tp::K_MATH::kTranslationColumn);

        if (const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, kFloorAbove, kFloorDepth); Floor.m_bHit)
        {
            m_Stand.SetColumn(tp::K_MATH::kTranslationColumn, Floor.m_Point);
        }
    }

    m_Mover.Start(m_Player.GetMatrix(), m_Stand, kFitRate, true);
    m_Player.PlayAction("door_open_ready");

    // Behind the player, as they will stand. That the pitch is the usual one is inferred.
    if (CSnowCamera& Camera = CSnowCamera::GetInstance(); CameraManager::GetInstance().IsActive(Camera))
    {
        static constexpr float kSeconds = 0.5f; // 0x140C2D460, and the three after it
        static constexpr float kCurve = 0.2f;
        static constexpr float kHandOver = 0.7f;
        static constexpr float kRate = 0.06f;

        LerpOption Option = LerpOption::InTime(kSeconds, kCurve);
        Option.m_HandOver = kHandOver;
        Option.m_Rate = kRate;
        Camera.TurnFromBehind(CCamera::GetYawOf(m_Stand.GetColumn(tp::K_MATH::kForwardColumn)) - m_Player.GetYaw(), 0.0f, Option);
    }
}

void StateActionOpenDoor::OnEnd(void)
{
    m_Player.PlaceAt(CMatrix(m_Player.GetMatrix()), true);
    SetInWorld(true);
    m_Player.EndSpecial();
}

bool StateActionOpenDoor::GoToPlace(float Seconds)
{
    if (m_Mover.Update(Seconds))
    {
        m_Player.AddWay(m_Mover.GetPosition() - m_Player.GetPosition());
        m_Player.SetYaw(m_Mover.GetYaw());
    }

    return m_Mover.IsGoing();
}

void StateActionOpenDoor::FollowFloor(float Seconds)
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kPart = 0.2f; // of what is left, in a sixtieth of a second

    const CVector Place = m_Player.GetPosition();
    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, kFloorAbove, kFloorDepth);

    if (Floor.m_bHit)
    {
        const float Share = 1.0f - std::pow(1.0f - kPart, Seconds * kFramesPerSecond);
        m_Player.AddWay({ 0.0f, (Floor.m_Point.m_Y - Place.m_Y) * Share, 0.0f });
    }
}

void StateActionOpenDoor::BeginToOpen(void)
{
    m_Player.PlaceAt(m_Stand, false);
    m_Player.PutOnFloor(kFloorDepth, false, kFloorAbove);
    m_Player.DropWay();

    // One leaf is pulled from either side, two are pulled from the one and pushed from the other.
    m_Player.PlayAction(("door_open_0" + std::to_string(1 + 2 * m_Leaves + m_Side)).c_str());
    m_Player.SetRootWayRate(1.0f, false);
    m_Player.SetRootTurnRate(1.0f);

    if (CActorDoor* const pDoor = FindDoor())
    {
        pDoor->StartOpening(true);
    }

    m_Step = Step::Goes;
}

bool StateActionOpenDoor::Update(float Seconds)
{
    static constexpr float kNever = -1.0f;
    static constexpr float kShortEnds[] = { kNever, kNever, 180.0f, 120.0f }; // frames of the motions, 0x140C2D410
    static constexpr float kThrough[] = { kNever, kNever, 195.0f, 105.0f };   // 0x140C2D420

    m_Player.SetUnhittableTime(kUnhittable);

    if (m_Step == Step::Fits)
    {
        m_Step = GoToPlace(Seconds) ? Step::Fits : Step::Opens;

        return false;
    }

    if (m_Step == Step::Opens)
    {
        BeginToOpen();
    }

    if (!m_Player.IsActionPlaying())
    {
        return true;
    }

    const int32_t Which = 2 * m_Leaves + m_Side;

    if (s_bShort && kShortEnds[Which] >= 0.0f && m_Player.IsAtFrame(kShortEnds[Which]))
    {
        return true;
    }

    if (!m_bIsBack && kThrough[Which] >= 0.0f && m_Player.IsAtFrame(kThrough[Which]))
    {
        SetInWorld(true);
        m_bIsBack = true;
    }

    if (!m_bIsBack)
    {
        FollowFloor(Seconds);
    }

    return false;
}

} // namespace snow
