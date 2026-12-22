#pragma once

#include <cmath>

/** @brief A place or a direction as Wwise has them: to the right, up, to the front. */
struct AkVector
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;

    bool operator==(const AkVector&) const = default;
};

constexpr float AkDot(const AkVector& First, const AkVector& Second) noexcept
{
    return First.m_X * Second.m_X + First.m_Y * Second.m_Y + First.m_Z * Second.m_Z;
}

constexpr AkVector AkAdd(const AkVector& First, const AkVector& Second) noexcept
{
    return { First.m_X + Second.m_X, First.m_Y + Second.m_Y, First.m_Z + Second.m_Z };
}

constexpr AkVector AkSubtract(const AkVector& First, const AkVector& Second) noexcept
{
    return { First.m_X - Second.m_X, First.m_Y - Second.m_Y, First.m_Z - Second.m_Z };
}

constexpr AkVector AkScale(const AkVector& Vector, float Factor) noexcept
{
    return { Vector.m_X * Factor, Vector.m_Y * Factor, Vector.m_Z * Factor };
}

constexpr AkVector AkCross(const AkVector& First, const AkVector& Second) noexcept
{
    return { First.m_Y * Second.m_Z - First.m_Z * Second.m_Y, First.m_Z * Second.m_X - First.m_X * Second.m_Z,
             First.m_X * Second.m_Y - First.m_Y * Second.m_X };
}

/** @brief Where something is, and where it looks. After Wwise's class of that name (36 bytes: front, top, place). */
struct AkTransform
{
    AkVector m_Front = { 0.0f, 0.0f, 1.0f };
    AkVector m_Top = { 0.0f, 1.0f, 0.0f };
    AkVector m_Position;

    /** @brief What retail takes: numbers, and two directions of length 1 at a right angle, about. 0x14097A720 (read). */
    bool IsValid(void) const noexcept
    {
        static constexpr float kShortest = 0.9f; // of the length squared
        static constexpr float kLongest = 1.1f;
        static constexpr float kLargestCosineSquared = 0.1f;

        const auto IsUnit = [](const AkVector& Vector)
        {
            const float LengthSquared = AkDot(Vector, Vector);

            return LengthSquared > kShortest && LengthSquared < kLongest;
        };

        const float Cosine = AkDot(m_Front, m_Top);
        const bool IsFinite = std::isfinite(m_Position.m_X) && std::isfinite(m_Position.m_Y) && std::isfinite(m_Position.m_Z);

        return IsFinite && IsUnit(m_Front) && IsUnit(m_Top) && Cosine * Cosine < kLargestCosineSquared;
    }

    /** @brief A place seen from here: how far to the right, up and to the front. */
    AkVector ToLocal(const AkVector& Place) const noexcept
    {
        const AkVector Way = AkSubtract(Place, m_Position);

        return { AkDot(Way, AkCross(m_Top, m_Front)), AkDot(Way, m_Top), AkDot(Way, m_Front) };
    }

    /** @brief The other way round. */
    AkVector ToWorld(const AkVector& Local) const noexcept
    {
        const AkVector Right = AkCross(m_Top, m_Front);

        return AkAdd(m_Position,
                     AkAdd(AkAdd(AkScale(Right, Local.m_X), AkScale(m_Top, Local.m_Y)), AkScale(m_Front, Local.m_Z)));
    }
};
