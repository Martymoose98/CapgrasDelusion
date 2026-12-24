#pragma once

#include <array>
#include <cstdint>

#include "game/BulletAbility.h"
#include "game/CActor.h"

/** @brief At whom a shot is aimed: up to 64 points on actors. 772 bytes in retail, set up in 0x140133240 (read). */
struct BulletAims
{
    static constexpr int32_t kMost = 64;

    /** @brief A point from here on is one of those that the player can aim at (slots 85 and 87), and not a ball for hits. */
    static constexpr int32_t kFirstTargetPoint = 1000;

    struct Aim
    {
        CActor::Handle m_Actor;
        int32_t m_Point = 0;

        // A place where nobody is. Retail puts an actor there that nobody sees (class 163), for three seconds.
        bool m_bIsPlace = false;
        tp::K_MATH::CVector m_Place;
    };

    int32_t m_Count = 0;
    std::array<Aim, kMost> m_Aims;

    void Add(const CActor& Actor, int32_t Point) noexcept;
    void AddPlace(const tp::K_MATH::CVector& Place) noexcept;

    /** @brief The one for a bullet of the shot: they take turns. Null for none. In 0x14031DBC0 (read). */
    const Aim* GetFor(int32_t Bullet) const noexcept;

    /**
     * @brief Looks for some in sight of a place, along its third axis. 0x1403138E0 (read).
     * @param Shooter is not one of them; null for none
     */
    static BulletAims Find(const ShootAbility& Shot, uint32_t Kinds, const tp::K_MATH::CMatrix& Place, const CActor* pShooter);

    /** @brief Whether a direction is in a cone about another one, both of length 1. @param Cone degrees, the whole of it */
    static bool IsInCone(const tp::K_MATH::CVector& Axis, const tp::K_MATH::CVector& Direction, float Cone) noexcept;
};
