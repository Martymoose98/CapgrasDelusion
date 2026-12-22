#include "game/Ladders.h"

#include <algorithm>
#include <cmath>

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::DotProduct;
using tp::K_MATH::GetLength;

Ladder::Rung Ladder::FindRung(const CVector& Place) const noexcept
{
    static constexpr float kRungsPerMetre = 2.0f;
    static constexpr float kRungHeight = 1.0f / kRungsPerMetre;
    static constexpr float kLeastRest = 0.1f; // a shorter rest is shared out among the others

    const float Length = GetLength(m_Upper - m_Lower);
    const float Over = Place.m_Y - m_Lower.m_Y;
    const int32_t Whole = static_cast<int32_t>(Length * kRungsPerMetre) + (std::fmod(Length, kRungHeight) < kLeastRest ? 0 : 1);

    Rung Found;
    Found.m_Count = std::max(Whole, 1); // retail divides by 0 when both ends are at one place
    Found.m_Height = Length / static_cast<float>(Found.m_Count);

    if (Over >= 0.0f && Found.m_Height > 0.0f)
    {
        Found.m_Index = std::clamp(static_cast<int32_t>((Found.m_Height * 0.5f + Over) / Found.m_Height), 0, Found.m_Count - 1);
    }

    Found.m_Place = { m_Lower.m_X, m_Lower.m_Y + static_cast<float>(Found.m_Index) * Found.m_Height, m_Lower.m_Z };

    return Found;
}

CVector Ladder::GetNearestPlace(const CVector& Place) const noexcept
{
    const CVector Way = m_Upper - m_Lower;
    const float Square = DotProduct(Way, Way);

    return Square == 0.0f ? m_Lower : m_Lower + Way * std::clamp(DotProduct(Place - m_Lower, Way) / Square, 0.0f, 1.0f);
}

float Ladder::GetDistance(const CVector& Place) const noexcept { return GetLength(Place - GetNearestPlace(Place)); }

CMatrix Ladder::GetPlaceBefore(const CVector& Place) const noexcept
{
    CMatrix Matrix = tp::K_MATH::MakeRotationY(std::atan2(-m_Normal.m_X, -m_Normal.m_Z));
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);

    return Matrix;
}

Ladders& Ladders::GetInstance(void)
{
    static Ladders s_Instance;

    return s_Instance;
}

/** @brief Whether the surface of a ball cuts a line: one that lies in it as a whole does not count. 0x1403514C0 (read). */
static bool CutsLine(const CVector& Center, float Radius, const CVector& From, const CVector& To) noexcept
{
    const bool IsFromInside = GetLength(From - Center) <= Radius;
    const bool IsToInside = GetLength(To - Center) <= Radius;

    if (IsFromInside || IsToInside)
    {
        return IsFromInside != IsToInside;
    }

    const CVector Way = To - From;
    const float Square = DotProduct(Way, Way);
    const float Part = Square > 0.0f ? DotProduct(Center - From, Way) / Square : 0.0f;

    return Part > 0.0f && Part < 1.0f && GetLength(From + Way * Part - Center) <= Radius;
}

const Ladder* Ladders::Find(const CVector& Feet, const CVector& Direction, bool IsInAir) const noexcept
{
    // Of 0x1406C6F20, which asks.
    static constexpr float kRadius = 0.7f;
    static constexpr float kAhead = 0.3f;
    static constexpr float kFacing = -0.7f; // the cosine of 45 degrees, nearly

    static constexpr float kUnderUpperEnd = 0.1f;

    const CVector Center = Feet + Direction * kAhead;

    for (const Ladder& Each : m_Ladders)
    {
        if (!Each.m_bIsEnabled || !CutsLine(Center, kRadius, Each.m_Lower, Each.m_Upper))
        {
            continue;
        }

        const bool IsOnTop = Center.m_Y > Each.m_Upper.m_Y - kUnderUpperEnd;
        const float Facing = DotProduct(Each.m_Normal, Direction) * (IsOnTop ? -1.0f : 1.0f);

        if ((!IsOnTop || !IsInAir) && Facing < kFacing)
        {
            return &Each;
        }
    }

    return nullptr;
}

void Ladders::SetEnabled(int32_t Number, bool Value) noexcept
{
    for (Ladder& Each : m_Ladders)
    {
        Each.m_bIsEnabled = Each.m_Number == Number ? Value : Each.m_bIsEnabled;
    }
}

bool Ladders::IsEnabled(int32_t Number) const noexcept
{
    return std::ranges::any_of(m_Ladders, [Number](const Ladder& Each) { return Each.m_Number == Number && Each.m_bIsEnabled; });
}
