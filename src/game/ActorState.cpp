#include "game/ActorState.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/PlaceMath.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CQuaternion;
using tp::K_MATH::CVector;

namespace actor_state
{

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kHalfCircleDegrees = 180.0f;
static constexpr float kCircleDegrees = 360.0f;

static float GetRadians(float Degrees) noexcept { return Degrees * kPi / kHalfCircleDegrees; }

static CVector GetPlace(const CMatrix& Matrix) noexcept { return Matrix.GetColumn(tp::K_MATH::kTranslationColumn); }
static CVector GetForward(const CMatrix& Matrix) noexcept { return Matrix.GetColumn(tp::K_MATH::kForwardColumn); }
static CVector GetUp(const CMatrix& Matrix) noexcept { return Matrix.GetColumn(tp::K_MATH::kUpColumn); }

/** @brief What is left of a vector when nothing of it goes along another one. */
static CVector Flatten(const CVector& Vector, const CVector& Normal) noexcept
{
    if (!tp::K_MATH::HasLength(Normal))
    {
        return Vector;
    }

    return Vector - Normal * (tp::K_MATH::DotProduct(Vector, Normal) / tp::K_MATH::DotProduct(Normal, Normal));
}

/** @brief Turns about an axis of length 1. 0x1400FA930 (read) makes the matrix itself. */
static CMatrix MakeRotationAbout(const CVector& Axis, float Angle) noexcept
{
    const float Sine = std::sin(Angle / 2.0f);
    const CQuaternion Turn = { Axis.m_X * Sine, Axis.m_Y * Sine, Axis.m_Z * Sine, std::cos(Angle / 2.0f) };

    return tp::K_MATH::MakeTransform({}, Turn, 1.0f);
}

// ---- the values ----------------------------------------------------------------------------------------------------------------

/** @brief One of the three numbers of "pss", "pse" or "upv"; null for another name. */
static const float* FindAxis(const Way& Line, std::string_view Name) noexcept
{
    static constexpr size_t kAxis = 3; // where the letter stands

    if (Name.size() != kAxis + 1)
    {
        return nullptr;
    }

    const std::string_view Point = Name.substr(0, kAxis);
    const CVector* const pPoint = Point == "pss" ? &Line.m_From : Point == "pse" ? &Line.m_To : Point == "upv" ? &Line.m_Up : nullptr;

    if (pPoint == nullptr)
    {
        return nullptr;
    }

    switch (Name[kAxis])
    {
    case 'x': return &pPoint->m_X;
    case 'y': return &pPoint->m_Y;
    case 'z': return &pPoint->m_Z;
    default: return nullptr;
    }
}

static bool GoesAlongLine(Kind Which) noexcept { return Which == Kind::MainMove || Which == Kind::NaviMapMove; }

void State::SetValue(std::string_view Name, float New) noexcept
{
    if (GoesAlongLine(m_Kind))
    {
        if (const float* const pAxis = FindAxis(m_Way, Name))
        {
            *const_cast<float*>(pAxis) = New;
            return;
        }

        if (Name == "sped")
        {
            m_Way.m_Speed = New;
            return;
        }

        if (Name == "aspd")
        {
            m_Way.m_TurnRate = New;
            return;
        }

        if (Name == "fuyx")
        {
            m_Way.m_bKeepsUp = New != 0.0f;
            return;
        }
    }

    if (Name == "time")
    {
        m_Seconds = New;
    }
    else if (Name == "iudp")
    {
        m_bGoesAhead = New != 0.0f;
    }
    else if (Name == "ifly")
    {
        m_bFlies = New != 0.0f;
    }
}

std::optional<float> State::GetValue(std::string_view Name, const CMatrix& Place) const noexcept
{
    if (GoesAlongLine(m_Kind))
    {
        if (const float* const pAxis = FindAxis(m_Way, Name))
        {
            return *pAxis;
        }

        if (Name == "sped")
        {
            return m_Way.m_Speed;
        }

        if (Name == "aspd")
        {
            return m_Way.m_TurnRate;
        }

        if (Name == "fuyx")
        {
            return m_Way.m_bKeepsUp ? 1.0f : 0.0f;
        }

        if (Name == "trad")
        {
            return m_Way.m_TurnRadius;
        }

        if (Name == "ised" && m_Kind == Kind::MainMove)
        {
            return HasPassedEnd(Place, m_Way) ? 1.0f : 0.0f;
        }
    }

    if (Name == "time")
    {
        return m_Seconds;
    }

    if (Name == "iudp")
    {
        return m_bGoesAhead ? 1.0f : 0.0f;
    }

    if (Name == "ifly")
    {
        return m_bFlies ? 1.0f : 0.0f;
    }

    return std::nullopt;
}

// ---- a way along a line --------------------------------------------------------------------------------------------------------

CVector FindGoal(const CMatrix& Place, const Way& Line) noexcept
{
    static constexpr float kAlongLine = 0.99900001f; // 0x140187790: looks along the line already
    static constexpr float kHalf = 0.5f;

    if (Line.m_Speed == 0.0f)
    {
        return Line.m_To;
    }

    const float Ahead = Line.m_TurnRate > 0.0f ? Line.m_Speed / GetRadians(Line.m_TurnRate) : Line.m_Speed;
    const CVector Whole = Line.m_To - Line.m_From;

    if (!tp::K_MATH::HasLength(Whole))
    {
        return Line.m_To;
    }

    const CVector Direction = tp::K_MATH::Normalize(Whole);
    const float Along = tp::K_MATH::DotProduct(Direction, GetForward(Place));

    if (std::fabs(Along) > kAlongLine)
    {
        return Line.m_To;
    }

    const float Passed = std::max(0.0f, tp::K_MATH::DotProduct(GetPlace(Place) - Line.m_From, Direction));
    const float Nearer = Along < 0.0f ? 0.0f : Along > kHalf ? kHalf - (Along - kHalf) * kHalf : Along;

    return Line.m_From + Direction * Passed + Direction * ((1.0f - Nearer) * Ahead);
}

CMatrix StepTo(const CMatrix& Place, const CVector& Goal, const Way& How, float Seconds) noexcept
{
    static constexpr float kUpRate = 3.0f; // 0x1401855E0

    const CVector From = GetPlace(Place);
    const CVector Left = Goal - From;
    CMatrix Result = Place;

    if (tp::K_MATH::HasLength(Left))
    {
        const CVector Up = GetUp(Place);
        CVector Axis = tp::K_MATH::Cross(GetForward(Place), tp::K_MATH::Normalize(Left));
        float Angle = tp::K_MATH::GetLength(Axis);

        if (tp::K_MATH::DotProduct(Axis, Up) < 0.0f)
        {
            Angle = -Angle;
            Axis = Axis * -1.0f;
        }

        const bool HasAxis = tp::K_MATH::HasLength(Axis);

        if (HasAxis || Angle <= 0.0f)
        {
            const float Most = GetRadians(How.m_TurnRate) * Seconds;
            Result = MakeRotationAbout(HasAxis ? tp::K_MATH::Normalize(Axis) : Up, std::clamp(Angle, -Most, Most)) * Result;

            if (How.m_bKeepsUp && tp::K_MATH::HasLength(tp::K_MATH::Cross(How.m_Up, GetForward(Result))))
            {
                const CMatrix Upright = LookAlong(GetForward(Result), How.m_Up, From);
                Result = Blend(Result, Upright, How.m_TurnRate / kCircleDegrees * Seconds * kUpRate);
            }
        }
    }

    Result.SetColumn(tp::K_MATH::kTranslationColumn, From + GetForward(Result) * (How.m_Speed * Seconds));

    return Result;
}

bool HasPassedEnd(const CMatrix& Place, const Way& Line) noexcept
{
    const CVector Position = GetPlace(Place);
    const CVector Forward = GetForward(Place);
    const CVector Whole = Line.m_To - Line.m_From;

    if (tp::K_MATH::DotProduct(Forward, Whole) < 0.0f)
    {
        return false;
    }

    if (tp::K_MATH::HasLength(Whole))
    {
        return tp::K_MATH::DotProduct(Position - Line.m_From, Whole) / tp::K_MATH::DotProduct(Whole, Whole) >= 1.0f;
    }

    // Without a line: near the end, and no longer on the way to it.
    const float Near = Line.m_Speed / GetRadians(Line.m_TurnRate);
    const CVector Left = Line.m_To - Position;

    return Near * Near > tp::K_MATH::DotProduct(Left, Left) && tp::K_MATH::DotProduct(Left, Forward) <= 0.0f;
}

float GetTurnRadius(const CMatrix& From, const CMatrix& To) noexcept
{
    const CVector Up = GetUp(From);
    const CVector Forward = Flatten(GetForward(To), Up);

    if (!tp::K_MATH::HasLength(Forward))
    {
        return 0.0f;
    }

    const CVector Axis = tp::K_MATH::Cross(GetForward(From), tp::K_MATH::Normalize(Forward));
    const float Angle = std::asin(std::min(tp::K_MATH::GetLength(Axis), 1.0f));

    if (Angle <= 0.0f)
    {
        return 0.0f;
    }

    const float Radius = tp::K_MATH::GetLength(Flatten(GetPlace(To) - GetPlace(From), Up)) / Angle;

    return tp::K_MATH::DotProduct(Up, Axis) > 0.0f ? Radius : -Radius;
}

CMatrix StepAlong(const CMatrix& Place, Way& Line, float Seconds) noexcept
{
    const float Height = GetPlace(Place).m_Y;
    Way Level = Line;
    Level.m_From.m_Y = Height;
    Level.m_To.m_Y = Height;

    CVector Goal = FindGoal(Place, Level);
    Goal.m_Y = Height;

    const CMatrix Next = StepTo(Place, Goal, Line, Seconds);
    Line.m_TurnRadius = GetTurnRadius(Place, Next);

    return Next;
}

CMatrix Blend(const CMatrix& From, const CMatrix& To, float Share) noexcept
{
    const CQuaternion Turn = tp::K_MATH::Slerp(tp::K_MATH::GetRotation(From), tp::K_MATH::GetRotation(To), Share);

    return tp::K_MATH::MakeTransform(tp::K_MATH::Lerp(GetPlace(From), GetPlace(To), Share), Turn, 1.0f);
}

} // namespace actor_state
