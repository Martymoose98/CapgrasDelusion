#pragma once

#include <memory>
#include <span>

#include "game/CModelMotionManager.h"
#include "libtp/mot/CMotionManagerBase.h"

/**
 * @brief Lets the bones of a .pbs swing on a model that the older engine moves: a motion manager of libtp's own kind that plays nothing. It
 * takes over the older one's pose in every step and gives the swinging joints back. Class name from RTTI (vtable 0x140AF4DA0; the manager
 * in it is SnowBonePhyMotionMan, vtable 0x140AF4D90).
 */
class SnowBonePhysicsBinder
{
public:
    /** @brief Null when the skeleton has none of the bones. The skeleton has to stay. 0x14015ECE0 (read). */
    static std::unique_ptr<SnowBonePhysicsBinder> Create(const tp::mot::Cjf& Skeleton, std::span<const tp::mot::PbsBone> Bones,
                                                         const tp::mot::tpMotPhyBoneCollision* Collision);

    /** @brief One step on the pose of the older manager. 0x14015EB00 (read). */
    void Update(float Seconds, const tp::K_MATH::CMatrix& Place, CModelMotionManager& Manager);

    tp::mot::PhysicsBoneSet& GetBones(void) noexcept { return m_Manager.GetPhysicsBones(); }
    tp::mot::CMotionManagerBase& GetManager(void) noexcept { return m_Manager; }

    /** @brief Its own chance, for the wind. +0x4410. */
    tp::math::XorShift128& GetRandom(void) noexcept { return m_Random; }

private:
    SnowBonePhysicsBinder(void) = default;

    tp::mot::CMotionManagerBase m_Manager; // +0x10
    tp::math::XorShift128 m_Random;        // +0x4410
};
