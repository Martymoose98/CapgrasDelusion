/** @brief What the programs of animals and bosses ask of places, directions and the level: the part of CActorHasScript for that. */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "game/CActorHasScript.h"
#include "game/PlaceMath.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptNatives.h"
#include "game/ScriptTable.h"
#include "libtp/math/VectorMath.h"

using namespace script_natives;
using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief What the programs stop at: 0x27. */
static constexpr uint32_t kBlocking = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) |
                                      ToMask(CollisionGroup::ComputerWall);

/** @brief What the last of these questions has found, whoever asked it: 0x142B630F0. */
static CollisionHit s_LastHit;

static CMatrix MakePlace(const CVector& Position, const CVector& Degrees) noexcept
{
    return MakePlaceYxz(Position, Degrees * kRadiansPerDegree);
}

/** @brief The matrix without its place. */
static CMatrix GetTurn(CMatrix Matrix) noexcept
{
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, {});

    return Matrix;
}

/** @brief The angles of a direction in somebody's axes, 0x14012D206 (read). A place that is their own lies ahead. */
static CVector GetAnglesTo(const CMatrix& Who, const CVector& Point) noexcept
{
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
    static constexpr CVector kLeft = { 1.0f, 0.0f, 0.0f };

    const CVector Way = tp::K_MATH::Transform(
        tp::K_MATH::Inverse(GetTurn(Who)), Point - Who.GetColumn(tp::K_MATH::kTranslationColumn));
    const CVector Direction = tp::K_MATH::HasLength(Way) ? tp::K_MATH::Normalize(Way) : CVector{ 0.0f, 0.0f, 1.0f };
    const bool IsUpright = !tp::K_MATH::HasLength(tp::K_MATH::Cross(Direction, kUp));

    return GetAnglesYxz(LookAlong(Direction, IsUpright ? kLeft : kUp, {}));
}

/** @brief How something that lies on a surface is turned: about x and z, as effects want it. 0x14012D818 (read). In radians. */
static CVector GetSurfaceAngles(const CVector& Normal) noexcept
{
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
    static constexpr float kPi = std::numbers::pi_v<float>;

    const auto Wrap = [](float Angle) { return std::remainder(Angle, 2.0f * kPi); };

    if (!tp::K_MATH::HasLength(Normal))
    {
        return {};
    }

    const CVector Direction = tp::K_MATH::Normalize(Normal);
    CMatrix Looks = Direction.m_Y > 0.0f ? tp::K_MATH::MakeRotationX(-kPi / 2.0f) : tp::K_MATH::MakeRotationX(kPi / 2.0f);

    if (tp::K_MATH::HasLength(tp::K_MATH::Cross(Direction, kUp)))
    {
        Looks = LookAlong(Direction, kUp, {});
    }

    const CVector Angles = GetAnglesYxz(Looks);

    // The other three angles for the same turn, if the first ones go over the top.
    if (std::fabs(Angles.m_X) > kPi / 2.0f)
    {
        return { Wrap(Angles.m_X + kPi), Wrap(kPi - Angles.m_Y), Wrap(Angles.m_Z + kPi) };
    }

    return Angles;
}

bool CActorHasScript::CallPlaceNative(int32_t Number, Values Arguments)
{
    static constexpr size_t kAfterAxis = 1;
    static constexpr size_t kAfterVector = 3;

    const int32_t Axis = GetInt(Arguments, 0);

    switch (static_cast<PlaceNative>(Number))
    {
    case PlaceNative::ToOwnAxes:
        Push(Value(GetAxis(tp::K_MATH::Transform(tp::K_MATH::Inverse(m_Matrix), GetVector(Arguments, kAfterAxis)), Axis)));
        return true;

    case PlaceNative::FromOwnAxes:
        Push(Value(GetAxis(tp::K_MATH::Transform(m_Matrix, GetVector(Arguments, kAfterAxis)), Axis)));
        return true;

    case PlaceNative::TurnFromOwnAxes:
        Push(Value(GetAxis(tp::K_MATH::Transform(GetTurn(m_Matrix), GetVector(Arguments, kAfterAxis)), Axis)));
        return true;

    case PlaceNative::GetPosition: Push(Value(GetAxis(GetPosition(), Axis))); return true;

    case PlaceNative::GetLastWay:
        Push(Value(GetAxis(tp::K_MATH::Transform(tp::K_MATH::Inverse(GetTurn(m_Matrix)), CActor::GetLastWay()), Axis)));
        return true;

    case PlaceNative::GetAngle: Push(Value(GetAxis(GetAnglesYxz(m_Matrix), Axis) * kDegreesPerRadian)); return true;

    case PlaceNative::SetPlace: m_Matrix = MakePlace(GetVector(Arguments, 0), GetVector(Arguments, kAfterVector)); return true;

    // Somewhere else, measured from where it is.
    case PlaceNative::MovePlace:
        m_Matrix = m_Matrix * MakePlace(GetVector(Arguments, 0), GetVector(Arguments, kAfterVector));
        return true;

    case PlaceNative::AddToPosition:
        m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition() + GetVector(Arguments, 0));
        return true;

    case PlaceNative::GetAngleTo:
        Push(Value(GetAxis(GetAnglesTo(m_Matrix, GetVector(Arguments, kAfterAxis)), Axis) * kDegreesPerRadian));
        return true;

    case PlaceNative::Turn:
    {
        const CMatrix Turned = MakePlace({}, GetVector(Arguments, kAfterAxis + kAfterVector));
        Push(Value(GetAxis(tp::K_MATH::Transform(Turned, GetVector(Arguments, kAfterAxis)), Axis)));
        return true;
    }

    case PlaceNative::GetSurfaceAngle:
        Push(Value(GetAxis(GetSurfaceAngles(GetVector(Arguments, kAfterAxis)), Axis) * kDegreesPerRadian));
        return true;

    // One of the numbered places of its model; far below 0 nothing.
    case PlaceNative::GetPartPlace:
    {
        static constexpr int32_t kLeastPart = -1000000; // 0x14011F331: 0xFFF0BDC1

        const int32_t Part = GetInt(Arguments, 0);
        const CVector Place = Part > kLeastPart ? GetPlaceOf(*this, Part).GetColumn(tp::K_MATH::kTranslationColumn) : CVector();
        Push(Value(Part > kLeastPart ? GetAxis(Place, GetInt(Arguments, 1)) : -1.0f));
        return true;
    }

    // The area in which it lives.
    case PlaceNative::IsInArea: Push(ToValue(IsInMoveArea(GetPosition()))); return true;

    case PlaceNative::IsTargetInArea:
    {
        const CActor* const pTarget = FindTarget();
        Push(ToValue(pTarget != nullptr && IsInMoveArea(pTarget->GetPosition())));
        return true;
    }

    case PlaceNative::GetAreaCenter:
    {
        const ScriptArea* const pArea = m_MoveArea >= 0 ? ScriptCallbacks::GetInstance().FindArea(m_MoveArea) : nullptr;
        Push(Value(pArea != nullptr ? GetAxis(pArea->m_Center, Axis) : 0.0f));
        return true;
    }

    default: return false;
    }
}

/** @brief 0x1402A61F0 and 0x1402A61A0 (read). */
bool CActorHasScript::IsInMoveArea(const CVector& Position) const
{
    return m_MoveArea < 0 || ScriptCallbacks::GetInstance().IsInArea(m_MoveArea, Position, Position);
}

/** @brief 0x14012E5C3 (read): from one point to another, on request without what belongs to somebody. */
static float CheckLineFor(CVector From, const CVector& To, bool PassesActors)
{
    static constexpr float kStep = 0.01f; // 0x140D4F030, behind the actor that was met
    static constexpr float kNothing = -1.0f;

    const CVector Start = From;
    const CVector Direction = tp::K_MATH::Normalize(To - From);

    while (tp::K_MATH::HasLength(To - From) && tp::K_MATH::DotProduct(To - From, Direction) > 0.0f)
    {
        s_LastHit = CollisionWorld::GetInstance().CheckLine(From, To, kBlocking);

        if (!s_LastHit.m_bHit)
        {
            return kNothing;
        }

        if (!PassesActors || CActor::Find({ s_LastHit.m_Owner.m_Index, s_LastHit.m_Owner.m_Serial }) == nullptr)
        {
            return tp::K_MATH::GetLength(s_LastHit.m_Point - Start);
        }

        From = s_LastHit.m_Point + Direction * kStep;
    }

    return kNothing;
}

bool CActorHasScript::CallCollisionNative(int32_t Number, Values Arguments)
{
    static constexpr size_t kAfterVector = 3;
    static constexpr size_t kAfterVectors = 6;

    switch (static_cast<CollisionNative>(Number))
    {
    case CollisionNative::HasFloorAhead: Push(ToValue(m_bHasFloorAhead)); return true;
    case CollisionNative::SetFloorAheadDistance: m_FloorAheadDistance = GetFloat(Arguments, 0); return true;
    case CollisionNative::SetFloorAheadHeight: m_FloorAheadHeight = GetFloat(Arguments, 0); return true;
    case CollisionNative::SetFloorAheadAngle: m_FloorAheadAngle = GetFloat(Arguments, 0) * kRadiansPerDegree; return true;

    // Whether the floor on which it was last is still the one under it.
    case CollisionNative::IsAtFloor:
    {
        static constexpr float kMore = 0.1f;

        Push(ToValue(tp::K_MATH::GetLength(GetFloor().m_Point - GetPosition()) < GetRadius() + kMore));
        return true;
    }

    case CollisionNative::GetFloorNormal: Push(Value(GetAxis(GetFloor().m_Normal, GetInt(Arguments, 0)))); return true;

    case CollisionNative::CheckLine:
        Push(Value(CheckLineFor(GetVector(Arguments, 0), GetVector(Arguments, kAfterVector), GetFloat(Arguments, kAfterVectors) != 0.0f)));
        return true;

    case CollisionNative::CheckSphere:
        s_LastHit = CollisionWorld::GetInstance().CheckSphere(GetVector(Arguments, 0), GetFloat(Arguments, kAfterVector), kBlocking);
        Push(ToValue(s_LastHit.m_bHit));
        return true;

    case CollisionNative::HasHit: Push(ToValue(s_LastHit.m_bHit)); return true;
    case CollisionNative::GetHitPoint: Push(Value(GetAxis(s_LastHit.m_Point, GetInt(Arguments, 0)))); return true;
    case CollisionNative::GetHitNormal: Push(Value(GetAxis(s_LastHit.m_Normal, GetInt(Arguments, 0)))); return true;

    // A program puts together several questions and says what came of them.
    case CollisionNative::SetHit:
        s_LastHit.m_bHit = GetFloat(Arguments, 0) != 0.0f;
        s_LastHit.m_Normal = GetVector(Arguments, 1);
        s_LastHit.m_Point = GetVector(Arguments, 1 + kAfterVector);
        s_LastHit.m_Group = GetInt(Arguments, 1 + kAfterVectors);
        s_LastHit.m_Material = GetInt(Arguments, 2 + kAfterVectors);
        s_LastHit.m_Number = GetInt(Arguments, 3 + kAfterVectors);
        return true;

    default: return false;
    }
}
