#include "game/BattleStatus.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

BattleStatus& BattleStatus::GetInstance(void)
{
    static BattleStatus s_Instance;

    return s_Instance;
}

void BattleStatus::Change(State New, const BattleStatusSetting& Setting)
{
    if (New == m_State)
    {
        return;
    }

    m_HoldSeconds = New == State::Battle ? Setting.m_Battle.m_Seconds : New == State::Near ? Setting.m_Near.m_Seconds : 0.0f;
    m_CalmSeconds = 0.0f;
    m_State = New;

    if (New == State::None)
    {
        m_Met.clear();
    }

    capgras::NotBuilt(0x1403C8D80, "the music that changes with a fight");
}

void BattleStatus::SetForced(bool IsForced, const BattleStatusSetting* pSetting)
{
    m_bIsForced = IsForced;

    if (pSetting != nullptr)
    {
        Change(IsForced ? State::Battle : State::None, *pSetting);
    }
}

void BattleStatus::Clear(void) noexcept
{
    const bool IsForced = m_bIsForced;
    *this = {};
    m_bIsForced = IsForced;
    m_State = IsForced ? State::Battle : State::None;
}

void BattleStatus::Meet(const CActor& Enemy, const BattleStatusSetting* pSetting)
{
    if (pSetting == nullptr || !Enemy.IsAlive() || (Enemy.GetKind() & CActor::Kind_Enemy) == 0)
    {
        return;
    }

    if (std::find(m_Met.begin(), m_Met.end(), Enemy.GetHandle()) == m_Met.end())
    {
        m_Met.push_back(Enemy.GetHandle());
    }

    Change(State::Battle, *pSetting);
}

/** @brief The middle of a ball: ahead is where the camera looks, over the ground. */
static CVector GetCenter(const BattleStatusSetting::Ball& Ball, const CVector& Waist) noexcept
{
    const CVector Look = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const float Yaw = std::atan2(Look.m_X, Look.m_Z);
    CMatrix Place = tp::K_MATH::MakeRotationY(Yaw);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Waist);

    return tp::K_MATH::Transform(Place, { Ball.m_Center[0], Ball.m_Center[1], Ball.m_Center[2] });
}

/** @brief Heights do not count. */
static bool IsInside(const CVector& Point, const CVector& Center, float Radius) noexcept
{
    return std::hypot(Point.m_X - Center.m_X, Point.m_Z - Center.m_Z) <= Radius;
}

/** @brief Nothing of the level between the two: 0x14065CF00 (read). Floors are looked through unless one is far above the other. */
static bool IsInSight(const BattleStatusSetting& Setting, const CVector& Player, const CVector& Enemy)
{
    const CVector Way = Enemy - Player;
    const float Pitch = std::atan2(Way.m_Y, std::hypot(Way.m_X, Way.m_Z));
    const size_t IsBelow = Way.m_Y > 0.0f ? 0 : 1;
    const bool CountsFloors = std::fabs(Way.m_Y) >= Setting.m_Heights[IsBelow] && std::fabs(Pitch) >= Setting.m_Angles[IsBelow];
    const uint32_t Groups = ToMask(CollisionGroup::Wall) | (CountsFloors ? ToMask(CollisionGroup::Floor) : 0);

    return !CollisionWorld::GetInstance().CheckLine(Player, Enemy, Groups).m_bHit;
}

void BattleStatus::Update(const BattleStatusSetting* pSetting, const CActor* pPlayer, float Seconds)
{
    if (pSetting == nullptr || pPlayer == nullptr || m_bIsHeld)
    {
        return;
    }

    const CVector Waist = pPlayer->GetWaist();
    const CVector NearCenter = GetCenter(pSetting->m_Near, Waist);
    const CVector BattleCenter = GetCenter(pSetting->m_Battle, Waist);
    bool HasNear = false;
    bool HasBattle = false;

    // Whoever climbs or goes through a door has got away, unless somebody is still near: 0x1406BFBC0 (read), but for riding.
    const auto* const pPlayable = dynamic_cast<const ActorPlayable*>(pPlayer);
    const bool GetsAway = pPlayable != nullptr && !pPlayable->HasFreeHands();

    // Retail looks at those near the player and once more at those that it has met; ours has all of them in one list.
    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & CActor::Kind_Enemy) == 0 || !Actor->IsAlive() || Actor->IsDead())
        {
            continue;
        }

        const CVector Enemy = Actor->GetWaist();
        const bool IsNear = IsInside(Enemy, NearCenter, pSetting->m_Near.m_Radius);
        const bool IsInBattle = IsInside(Enemy, BattleCenter, pSetting->m_Battle.m_Radius);

        if ((IsNear || IsInBattle) && IsInSight(*pSetting, Waist, Enemy))
        {
            HasNear = HasNear || IsNear;
            HasBattle = HasBattle || IsInBattle;
        }
    }

    if (m_State != State::None && m_HoldSeconds > 0.0f)
    {
        m_HoldSeconds -= Seconds;
    }
    else if (HasNear || HasBattle)
    {
        m_HoldSeconds = 0.0f;
        m_CalmSeconds = 0.0f;
    }
    else
    {
        m_CalmSeconds += Seconds;
    }

    if (m_bIsForced)
    {
        m_State = State::Battle;
        return;
    }

    if (HasBattle)
    {
        Change(State::Battle, *pSetting);
    }
    else if (HasNear && m_State == State::None)
    {
        Change(State::Near, *pSetting);
    }
    else if (m_State != State::None && ((m_HoldSeconds <= 0.0f && m_CalmSeconds >= pSetting->m_CalmSeconds) ||
                                         (GetsAway && !HasNear)))
    {
        Change(State::None, *pSetting);
    }
}

} // namespace snow
