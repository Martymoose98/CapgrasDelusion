#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/PlayerInput.h"
#include "libtp/math/KMath.h"

namespace snow
{
class ActorPlayable;
}

/** @brief A place to which the player shall go by themselves, in whatever map they are then. */
struct WayPlace
{
    tp::K_MATH::CVector m_Place;  // its height does not count
    bool m_bUses = false;         // presses the button for doors and people there, and is only then done
    bool m_bFights = false;       // from there on it fights until no enemy is near and nothing lies about, or for so long
};

/** @brief For tests: goes after somebody who may be anywhere in the map, by the nets of its ways, and jumps where it does not get on. */
class TestChase
{
public:
    /** @brief The way to go now, over the ground, towards somebody who is this way from the player. */
    tp::K_MATH::CVector GetWay(const tp::K_MATH::CVector& Now, const tp::K_MATH::CVector& Straight, float Seconds);

    /** @brief Whether it is time to jump. */
    bool Jumps(void) const noexcept { return m_bJumps; }

private:
    std::vector<tp::K_MATH::CVector> m_Route;
    size_t m_Next = 0;
    float m_RouteSeconds = 0.0f; // that the route has been good for
    float m_StuckSeconds = 0.0f;
    tp::K_MATH::CVector m_StuckPlace;
    bool m_bJumps = false;
};

/**
 * @brief For tests: walks from place to place along the nets of the map's ways, as a player would who knows them. Ours. It says in the log
 * when it is where, and where it does not get on.
 */
class TestWay
{
public:
    explicit TestWay(std::vector<WayPlace> Places) noexcept : m_Places(std::move(Places)) {}

    bool IsEmpty(void) const noexcept { return m_Places.empty(); }

    /** @brief How many of the places it has been to, or has given up. */
    size_t GetPlacesDone(void) const noexcept { return m_Next; }
    bool IsDone(void) const noexcept { return !m_Places.empty() && m_Next >= m_Places.size() && m_Played - m_DoneAt > kAfterwards; }

    /** @brief Whether it has come to where it shall fight, and somebody is still there. */
    bool IsFighting(void) const noexcept { return m_bFights; }

    /** @brief What the hands do in this frame. */
    PlayerInput Update(const snow::ActorPlayable& Player, float Seconds);

private:
    static constexpr float kAfterwards = 4.0f; // seconds in which one can still see what comes of it

    void FindRoute(const tp::K_MATH::CVector& From);
    void GoOn(const tp::K_MATH::CVector& Now, const char* pWhy);

    /** @brief At a place where it shall fight: whether that goes on. */
    bool Fight(const tp::K_MATH::CVector& Now, float Seconds);

    std::vector<WayPlace> m_Places;
    size_t m_Next = 0;
    std::vector<tp::K_MATH::CVector> m_Route; // through the net to the next place, that place last
    size_t m_RouteNext = 0;
    std::string m_Map;                        // for which the route is
    bool m_bFights = false;
    float m_FightSeconds = 0.0f;
    float m_Played = 0.0f;                    // seconds
    float m_DoneAt = 0.0f;
    float m_StuckSeconds = 0.0f;
    tp::K_MATH::CVector m_StuckPlace;
    int32_t m_StuckCount = 0;
};
