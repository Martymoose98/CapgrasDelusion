#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "libtp/math/KMath.h"

class CActor;

/**
 * @brief The actors near one that moves, and how they make room for each other: every one is a sphere with a weight, and the lighter one
 * gives way. In retail these are functions of the actor manager and its list at +0x66998; the class is ours.
 */
class ActorCrowd
{
public:
    /** @brief The nearest first. */
    explicit ActorCrowd(std::vector<CActor*> Near = {}) noexcept : m_Near(std::move(Near)) {}

    /**
     * @brief The solid actors, by how far their spheres are from a place, the nearest first. 0x14014A160 with 0x14014D6A0 (read). Retail
     * looks only into the cells round the player, of a grid of 128 x 128.
     */
    static ActorCrowd Find(const tp::K_MATH::CVector& Place, const CActor& Except);

    bool IsEmpty(void) const noexcept { return m_Near.empty(); }

    /** @brief The nearest first. No more than 64 take part in anything. */
    const std::vector<CActor*>& GetNear(void) const noexcept { return m_Near; }

    /**
     * @brief Changes the way of one that moves so that it ends outside of the heavier ones, and pushes the lighter ones ahead of it. If
     * they cannot give way it stops where it touches them. 0x14014E240 (read).
     * @return whether it got its way: then those that were pushed have to go theirs
     */
    bool MakeRoom(CActor& Mover);

    /** @brief The pushed ones go their way, against the level as always. 0x14014EA90 (read). */
    void MovePushed(float Seconds, uint32_t Frame);

private:
    struct Sphere
    {
        tp::K_MATH::CVector m_Center;
        float m_Radius;
    };

    static constexpr size_t kMost = 64;
    static constexpr size_t kMostHeavier = 6; // so many of the nearest are asked whether they are heavier

    /** @brief Puts one of them outside of a sphere, and with it those that it runs into then. 0x140148EF0 (read). False if one cannot. */
    bool PushAside(const Sphere& Pusher, float Weight, size_t Index);

    std::vector<CActor*> m_Near;
    int32_t m_Steps = 0; // 0x142D0EA70
};
