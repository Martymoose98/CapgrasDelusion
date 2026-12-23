#pragma once

#include <cstdint>
#include <vector>

#include "libtp/math/KMath.h"

/** @brief A ladder of the level, from one end to the other. 64 bytes in retail, filled by 0x140408E30 (read); the name is ours. */
struct Ladder
{
    /** @brief Where on it somebody is: each rung is about half a metre over the one before. */
    struct Rung
    {
        int32_t m_Index = 0; // from the lower end on, less than
        int32_t m_Count = 0;
        float m_Height = 0.0f;        // of one, in metres
        tp::K_MATH::CVector m_Place;  // over the lower end, whether the ladder leans or not
    };

    /** @brief The rung that is nearest to a height. 0x1405941E0 (read). */
    Rung FindRung(const tp::K_MATH::CVector& Place) const noexcept;

    /** @brief The nearest place on it, between its ends. 0x14065C6A0 (read), and how far that is: 0x14065C8E0 (read). */
    tp::K_MATH::CVector GetNearestPlace(const tp::K_MATH::CVector& Place) const noexcept;
    float GetDistance(const tp::K_MATH::CVector& Place) const noexcept;

    /** @brief At a place on it, looking at the ladder. 0x1404093D0 (read). */
    tp::K_MATH::CMatrix GetPlaceBefore(const tp::K_MATH::CVector& Place) const noexcept;

    tp::K_MATH::CVector m_Lower;
    tp::K_MATH::CVector m_Upper;  // +0x10
    tp::K_MATH::CVector m_Normal; // +0x20, to the side on which it is climbed; from the turn of the first of the two ends
    int32_t m_Number = 0;         // +0x30
    bool m_bIsEnabled = true;     // +0x34
};

/** @brief The ladders of the map: retail's object at 0x1447C2880. The name is ours. */
class Ladders
{
public:
    static Ladders& GetInstance(void);

    /** @brief From where a ladder can be taken. */
    struct Reach
    {
        float m_Radius; // of a ball that has to touch it,
        float m_Ahead;  // so far before the feet
        float m_Facing; // the greatest cosine of the way there and the side on which it is climbed
    };

    static constexpr Reach kUsual = { 0.7f, 0.3f, -0.7f };
    static constexpr Reach kFromSide = { 0.8f, 0.3f, -0.7f };
    static constexpr Reach kInSideRoom = { 0.5f, 0.5f, -0.9f };

    void Set(std::vector<Ladder> OfMap) { m_Ladders = std::move(OfMap); }
    void Clear(void) noexcept { m_Ladders.clear(); }

    /**
     * @brief The ladder that somebody wants to climb: near enough, and they go towards it, or over its upper end when they stand up there.
     * 0x140408FE0 with the end of 0x1406C6F20 (read).
     * @param Feet
     * @param Direction to where the stick points, of length 1 or 0
     * @param IsInAir then only from below its upper end
     */
    const Ladder* Find(const tp::K_MATH::CVector& Feet, const tp::K_MATH::CVector& Direction, bool IsInAir,
                       const Reach& From = kUsual) const noexcept;

    /** @brief _SetEnableLadder and _SetDisableLadder: 0x1404094A0 (read). */
    void SetEnabled(int32_t Number, bool Value) noexcept;

    /** @brief Whether the map still has it, and nobody has switched it off. */
    bool IsEnabled(int32_t Number) const noexcept;

    const std::vector<Ladder>& GetAll(void) const noexcept { return m_Ladders; }

private:
    std::vector<Ladder> m_Ladders;
};
