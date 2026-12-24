#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/DamageInfo.h"

/**
 * @brief All hits of a frame: who strikes puts them in, and once everybody has decided what to do, but before the models follow, each is
 * tried on those whom it can meet. The name is that of the original's markers; there is one, at 0x1411AF350.
 */
class DamageMan
{
public:
    static constexpr size_t kMaxHits = 1024;

    static DamageMan& GetInstance(void);

    /** @brief The number of a new blow. From 0x1411AF340 on, one row of numbers for each kind of hit (read where they are used). */
    uint32_t MakeBlow(int32_t Kind) noexcept;

    /** @brief One more hit for this frame; false when there are too many. 0x1403713C0 (read). */
    bool Add(const DamageInfo& Hit);

    /** @brief 0x140372570 (read). The hits stay where they are until Clear. */
    void Execute(void);

    /** @brief At the start of a frame and at the end of a map. 0x1407107E0 (read). */
    void Clear(void) noexcept { m_Hits.clear(); }

    std::span<const DamageInfo> GetHits(void) const noexcept { return m_Hits; }

    /**
     * @brief Tries one hit: first on its target, then on the others in their order. Part of 0x14036F9B0 (read).
     * @param Others whom else it could meet, as far as their place goes
     */
    static void ExecuteHit(DamageInfo& Hit, std::span<CActor* const> Others);

    /** @brief Which of somebody's balls a hit touches, or -1. */
    static int32_t FindTouchedBall(const CActor& Whom, const DamageInfo& Hit, const tp::K_MATH::CMatrix& Place) noexcept;

    /**
     * @brief Where a ball touches the collision that moves with somebody's model, if they are hit there.
     * In 0x14036F9B0 (read): ellipsoids and rings do not.
     */
    static CollisionHit FindTouchedBody(const CActor& Whom, const DamageInfo& Hit);

    /** @brief Whether it touches somebody who is a box: 0x1401A1340 and 0x1401A1140 (read); 0x1401A1570 for rings was not. */
    static bool TouchesHitBox(const CActor& Whom, const DamageInfo& Hit, const tp::K_MATH::CMatrix& Place) noexcept;

private:
    DamageMan(void);

    static void Collect(const DamageInfo& Hit, std::vector<CActor*>& Others);

    std::vector<DamageInfo> m_Hits; // never moves: room for all from the start
    std::array<uint32_t, CActor::kHitKinds> m_NextBlows = { 1, 1, 1, 1 };
};

/** @brief The shapes of a hit against a ball. */
namespace DamageShape
{

/** @brief 0x1400E1870 (read). */
bool TouchesBall(const tp::K_MATH::CVector& Center, float Radius, const tp::K_MATH::CVector& Point, float Size) noexcept;

/** @brief The ball's radius makes each axis longer. 0x1400A2820 (read). @param Axes half of each */
bool TouchesEllipsoid(const tp::K_MATH::CVector& Center, float Radius, const tp::K_MATH::CMatrix& Place,
                      const tp::K_MATH::CVector& Axes) noexcept;

/**
 * @brief A box against a hit that is not a ball either. Retail lets GJK find the nearest points (0x1400A2A30, read); ours has no need of
 * it for these two shapes.
 * @param Box its middle and its axes, without a scale
 */
bool TouchesBox(const tp::K_MATH::CMatrix& Box, const tp::K_MATH::CVector& HalfEdges, const tp::K_MATH::CMatrix& Place,
                const tp::K_MATH::CVector& Axes) noexcept;

/**
 * @brief The shell of a ball, cut off on each of the three axes. 0x1400E1A60 (read): the matrix must not be scaled.
 * @param Extent how far it reaches on each: a part of Size, or metres when it is below 0
 */
bool TouchesRing(const tp::K_MATH::CVector& Center, float Radius, const tp::K_MATH::CMatrix& Place, float Size,
                 const tp::K_MATH::CVector& Extent, float Thickness) noexcept;

} // namespace DamageShape
