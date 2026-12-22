#include "game/PlayerNeckController.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/ActorMan.h"
#include "game/CollisionWorld.h"
#include "game/PlayableManager.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

static constexpr float kStraight = 0.001f; // 0x140ABDC10

bool player_neck_controller::IsActive(void) const noexcept
{
    return m_pSpec != nullptr && std::all_of(m_bIsActive.begin(), m_bIsActive.end(), [](bool IsOn) { return IsOn; });
}

bool player_neck_controller::IsTurned(void) const noexcept { return fabsf(GetYaw()) > kStraight || fabsf(GetPitch()) > kStraight; }

void player_neck_controller::SetActive(Switch By, bool IsActive, bool AtOnce) noexcept
{
    m_bIsActive[static_cast<size_t>(By)] = IsActive;

    if (!this->IsActive())
    {
        Reset(AtOnce);
        m_ForcedPoint.reset();
    }
}

void player_neck_controller::AddPoint(int32_t Number, const CVector& Place, float Distance)
{
    static constexpr size_t kMaxPoints = 64;

    if (m_Points.size() < kMaxPoints)
    {
        m_Points.push_back({ Number, Place, Distance });
    }
}

void player_neck_controller::RemovePoint(int32_t Number) noexcept
{
    const auto Found = std::find_if(m_Points.begin(), m_Points.end(), [Number](const Point& Next) { return Next.m_Number == Number; });

    if (Found != m_Points.end())
    {
        m_Points.erase(Found);
    }
}

void player_neck_controller::Reset(bool AtOnce) noexcept
{
    m_Target = Target::None;
    m_Actor = {};

    for (lerp_parameter<float>* const pAngle : { &m_Yaw, &m_Pitch })
    {
        if (AtOnce || m_pSpec == nullptr)
        {
            pAngle->Set(0.0f);
        }
        else
        {
            pAngle->Start(pAngle->Get(), 0.0f, LerpOption::ByRate(m_pSpec->m_ReturnRate));
        }
    }
}

void player_neck_controller::Look(Target At, const CActor::Handle& Actor, const CVector& Place, float Distance) noexcept
{
    m_Target = At;
    m_Actor = Actor;
    m_Place = Place;
    m_Distance = Distance;
    m_Next = Target::Enemy;
}

std::optional<CVector> player_neck_controller::FindTargetPlace(void) const
{
    if (m_Target == Target::None)
    {
        return std::nullopt;
    }

    if (m_Target == Target::Point)
    {
        return m_Place;
    }

    if (m_Target == Target::Forced)
    {
        return m_ForcedPoint;
    }

    const CActor* const pActor = CActor::Find(m_Actor);

    return pActor != nullptr ? std::optional(pActor->GetLookPlace()) : std::nullopt;
}

/** @brief Where Place is, seen from the head: a direction along its axes. */
static CVector GetDirectionFrom(const CMatrix& Head, const CVector& Place) noexcept
{
    const CVector Way = Place - Head.GetColumn(tp::K_MATH::kTranslationColumn);

    return tp::K_MATH::Normalize({ tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kLeftColumn), Way),
                                   tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kUpColumn), Way),
                                   tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kForwardColumn), Way) });
}

/** @brief 0x1406DBD30 (read). */
static float GetYawOf(const CVector& Direction) noexcept { return atan2f(Direction.m_X, Direction.m_Z); }

/** @brief 0x1406DB8C0 (read): below 0 for what is above. */
static float GetPitchOf(const CVector& Direction) noexcept
{
    return atan2f(-Direction.m_Y, sqrtf(Direction.m_X * Direction.m_X + Direction.m_Z * Direction.m_Z));
}

bool player_neck_controller::CanSee(Target At, const CVector& Place, const CMatrix& Head, float Distance, bool IsCurrent) const
{
    static constexpr float kFurther = 1.0f;      // metres
    static constexpr float kFurtherAngle = 5.0f; // degrees
    static constexpr float kHalfTurn = 180.0f;   // from here on an angle is no limit
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / kHalfTurn;
    static constexpr uint32_t kFloorsAndWalls = 3;

    const NeckSpec::Limit& Limit = m_pSpec->m_Limits[static_cast<size_t>(At)];
    const CVector Eyes = Head.GetColumn(tp::K_MATH::kTranslationColumn);

    if (!tp::K_MATH::IsFinite(Place) || (Distance > 0.0f && tp::K_MATH::GetLength(Place - Eyes) > Distance + (IsCurrent ? kFurther : 0.0f)))
    {
        return false;
    }

    const CVector Direction = GetDirectionFrom(Head, Place);
    const auto IsWithin = [IsCurrent](float Angle, float Degrees)
    {
        return Degrees <= 0.0f || Degrees >= kHalfTurn ||
               fabsf(Angle) <= (Degrees + (IsCurrent ? kFurtherAngle : 0.0f)) * kRadiansPerDegree;
    };

    if (!IsWithin(GetYawOf(Direction), Limit.m_Yaw) || !IsWithin(GetPitchOf(Direction), Limit.m_Pitch))
    {
        return false;
    }

    // What belongs to an actor is no wall.
    const CollisionHit Between = CollisionWorld::GetInstance().CheckLine(Eyes, Place, kFloorsAndWalls);

    return !Between.m_bHit || CActor::Find({ Between.m_Owner.m_Index, Between.m_Owner.m_Serial }) != nullptr;
}

bool player_neck_controller::LookAtActor(Target At, uint32_t Kinds, const CActor& Self, const CMatrix& Head)
{
    const CVector Eyes = Head.GetColumn(tp::K_MATH::kTranslationColumn);
    const float Limit = m_pSpec->m_Limits[static_cast<size_t>(At)].m_Distance;
    const CActor* pNearest = nullptr;
    float Nearest = 0.0f;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & Kinds) == 0 || Actor.get() == &Self)
        {
            continue;
        }

        const CVector Place = Actor->GetLookPlace();
        const float Distance = tp::K_MATH::GetLength(Place - Eyes);

        if ((Limit <= 0.0f || Distance < Limit) && (pNearest == nullptr || Distance < Nearest) && CanSee(At, Place, Head, 0.0f, false))
        {
            pNearest = Actor.get();
            Nearest = Distance;
        }
    }

    if (pNearest != nullptr)
    {
        Look(At, pNearest->GetHandle(), {}, 0.0f);
    }

    return pNearest != nullptr;
}

bool player_neck_controller::LookAtPoint(const CMatrix& Head)
{
    const CVector Eyes = Head.GetColumn(tp::K_MATH::kTranslationColumn);
    const Point* pNearest = nullptr;
    float Nearest = 0.0f;

    for (const Point& Next : m_Points)
    {
        const float Distance = tp::K_MATH::GetLength(Next.m_Place - Eyes);
        const float Limit = Next.m_Distance > 0.0f ? Next.m_Distance : m_pSpec->m_Limits[static_cast<size_t>(Target::Point)].m_Distance;

        if ((pNearest == nullptr || Distance < Nearest) && CanSee(Target::Point, Next.m_Place, Head, Limit, false))
        {
            pNearest = &Next;
            Nearest = Distance;
        }
    }

    if (pNearest != nullptr)
    {
        Look(Target::Point, {}, pNearest->m_Place,
             pNearest->m_Distance > 0.0f ? pNearest->m_Distance : m_pSpec->m_Limits[static_cast<size_t>(Target::Point)].m_Distance);
    }

    return pNearest != nullptr;
}

void player_neck_controller::Choose(float Seconds, const CActor& Self, const CMatrix& Head)
{
    static constexpr float kSecondsUntilNextSearch = 1.0f;
    static constexpr float kPointGoesOn = 0.3f; // metres that a point may be further away than it had to be
    static constexpr uint32_t kEnemies = CActor::Kind_Enemy | 0x800;
    static constexpr uint32_t kCompanions = CActor::Kind_Companion | 0x10;

    if (!IsActive())
    {
        Reset(false);
        return;
    }

    m_YawRate.Update(Seconds);

    if (m_ForcedPoint)
    {
        Look(Target::Forced, {}, {}, 0.0f);
        return;
    }

    if (const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();
        m_bLooksAtBook && pBook != nullptr && pBook->IsPresent())
    {
        Look(Target::Book, pBook->GetHandle(), {}, 0.0f);
        return;
    }

    if (m_Target == Target::Book)
    {
        Reset(false);
        m_bLooksAtBook = false;
    }

    if (m_Target != Target::None)
    {
        const std::optional<CVector> Place = FindTargetPlace();
        const float Limit = m_Distance > 0.0f ? m_Distance : m_pSpec->m_Limits[static_cast<size_t>(m_Target)].m_Distance;
        const bool IsPoint = m_Target == Target::Point;

        if (m_Target == Target::Forced || !Place || !CanSee(m_Target, *Place, Head, Limit + (IsPoint ? kPointGoesOn : 0.0f), !IsPoint))
        {
            Reset(false);
        }
        else if (m_Target != Target::Enemy && m_Target != Target::Person)
        {
            m_Next = Target::Enemy;
            return;
        }
    }

    m_SearchTime = std::max(m_SearchTime - Seconds, 0.0f);

    if (m_SearchTime > 0.0f)
    {
        return;
    }

    // One kind in a frame, the most important first. Retail also takes only ten of them in a frame.
    bool HasFound = false;

    switch (m_Next)
    {
    case Target::Enemy:
        HasFound = LookAtActor(Target::Enemy, kEnemies, Self, Head);
        m_Next = Target::Point;
        break;

    case Target::Point:
        HasFound = LookAtPoint(Head);
        m_Next = Target::Person;
        break;

    case Target::Person:
        HasFound = LookAtActor(Target::Person, CActor::Kind_Person, Self, Head);
        m_Next = Target::Companion;
        break;

    default:
        HasFound = LookAtActor(Target::Companion, kCompanions, Self, Head);
        m_Next = Target::Enemy;
        break;
    }

    if (HasFound)
    {
        m_Next = Target::Enemy;
        m_SearchTime = kSecondsUntilNextSearch;
    }
}

/** @brief 0x140621DF0 (read): 0 at From or before it, 1 at To or behind it. */
static float GetShare(float Value, float From, float To) noexcept
{
    return From == To ? 1.0f : (std::clamp(Value, From, To) - From) / (To - From);
}

void player_neck_controller::Update(float Seconds, const CMatrix& Head, bool IsMoving) noexcept
{
    static constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    static constexpr float kRateOfRate = 0.04f; // 0x3D23D70A at 0x140622280

    if (m_pSpec == nullptr)
    {
        Reset(true);
        return;
    }

    if (const std::optional<CVector> Place = FindTargetPlace())
    {
        const CVector Direction = GetDirectionFrom(Head, *Place);
        const float Yaw = IsMoving ? std::clamp(GetYawOf(Direction), -m_pSpec->m_MovingYaw, m_pSpec->m_MovingYaw)
                                   : std::clamp(GetYawOf(Direction), m_pSpec->m_YawMin, m_pSpec->m_YawMax);
        const float Pitch = std::clamp(GetPitchOf(Direction), m_pSpec->m_PitchMin, m_pSpec->m_PitchMax);

        const auto GetRate = [this](float From, float To)
        {
            const float Way = fabsf(remainderf(To - From, kFullTurn));

            return (GetShare(Way, m_pSpec->m_LeastAngle, m_pSpec->m_GreatestAngle) * (m_pSpec->m_GreatestRate - m_pSpec->m_LeastRate) +
                    m_pSpec->m_LeastRate) *
                   m_Speed;
        };

        m_YawRate.Start(m_YawRate.Get(), GetRate(GetYaw(), Yaw), LerpOption::ByRate(kRateOfRate));
        m_Yaw.Start(GetYaw(), Yaw, LerpOption::ByRate(m_YawRate.Get()));
        m_Pitch.Start(GetPitch(), Pitch, LerpOption::ByRate(GetRate(GetPitch(), Pitch)));
    }
    else if (m_Target != Target::None)
    {
        Reset(false);
    }

    m_Yaw.Update(Seconds);
    m_Pitch.Update(Seconds);
}

} // namespace snow
