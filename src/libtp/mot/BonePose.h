#pragma once

#include <span>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/**
 * @brief Where a bone is, seen from its parent. A CJF stores its rest pose in this form, and retail works with it in memory. The name is
 * ours.
 */
struct BonePose
{
    K_MATH::CQuaternion m_Rotation;
    K_MATH::CVector m_Position;
    float m_Unknown1C = 0.0f; // 0 in every shipped skeleton
    K_MATH::CVector m_Scale = { 1.0f, 1.0f, 1.0f };
    float m_Unknown2C = 0.0f; // 0 in every shipped skeleton
};

static_assert(sizeof(BonePose) == 48);

/** @brief Position * rotation, and * scale if asked for. Inlined in 0x140845360 (read). */
K_MATH::CMatrix MakeMatrix(const BonePose& Pose, bool WithScale) noexcept;

/**
 * @brief Goes a part of the way to another pose, every bone on its shortest turn at an even speed: between two motions of one channel.
 * Inlined in 0x14083E000 and 0x1403FEA90 (read).
 */
void Blend(std::span<BonePose> Pose, std::span<const BonePose> Other, float Passed, bool WithScale) noexcept;

/**
 * @brief The same for one bone, with the turn on a straight line: between channels, and out of a pose that was kept. Inlined in
 * 0x140844AD0, 0x14083E000 and their older counterparts (read).
 */
void Mix(BonePose& Pose, const BonePose& Other, float Passed, bool WithScale) noexcept;

/**
 * @brief Puts a part of a difference on top of a pose, in the space of the bone's parent: turn after turn, and the position turned with it.
 * Inlined in 0x140844AD0 and 0x1403FEE70 (read).
 */
void Add(BonePose& Pose, const BonePose& Difference, float Share, bool WithScale) noexcept;

} // namespace tp::mot
