#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "libtp/math/XorShift128.h"
#include "libtp/mot/PhysicsBone.h"

namespace tp::mot
{

/** @brief All swinging bones of one model. The name is ours: retail has none in its type information (it is at +0x240 of the manager). */
class PhysicsBoneSet
{
public:
    static constexpr int32_t kAllJoints = -1;

    /** @brief Makes the bones that the skeleton has, in the file's order, and hangs them up. 0x140843B10 (read). */
    void Bind(std::span<const PbsBone> Records, const CMotionManagerBase& Manager);
    void Clear(void) noexcept { m_Bones.clear(); }

    /**
     * @brief Another record for a bone that is there, which begins anew with it. The axis stays when the record names none. 0x140623FB0
     * (read). False when no bone hangs on that joint.
     */
    bool Replace(const PbsBone& Record, const CMotionManagerBase& Manager) noexcept;

    /** @brief Whether the floor under the model holds the bones. */
    void SetHasFloor(bool Value) noexcept;

    /** @brief The shapes first, then every bone in the file's order: one that hangs on another is stepped after it. 0x140843E70 (read). */
    void Update(float Seconds, CMotionManagerBase& Manager, CPhysicalBoneCollision* Collision);

    /** @brief They hang still where the pose has them. 0x140843F10 (read). */
    void Reset(const CMotionManagerBase& Manager) noexcept;

    /** @brief And the pose follows them at once, though no time passes. 0x140843F70 (read). */
    void ResetAndUpdate(CMotionManagerBase& Manager, const CPhysicalBoneCollision* Collision);

    /** @brief In the next step the model is somewhere else, and the bones go along as they are. +0x28. */
    void MoveAlong(void) noexcept { m_bIsMoved = true; }

    /** @brief 0x140844050 (read), and 0x140846C80 in front of it. */
    void AddWind(const K_MATH::CVector& AtStart, const K_MATH::CVector& AtEnd, math::XorShift128& Random, float Unevenness) noexcept;

    /** @brief How much a joint's bone answers to the wind. 0x1408440F0 (read). */
    void SetWindResponse(float Response, int32_t Joint) noexcept;

    /** @brief The motion alone, at once or after a time. 0x140844230 (read). */
    void FadeToMotion(float Seconds) noexcept;

    /** @brief Back to swinging, for one joint or for all. 0x140844130 and 0x1408441B0 (read). */
    void FadeToPhysics(float Seconds, int32_t Joint) noexcept;

    /** @brief How much of the motion the bone of a joint keeps, at once. A part of 0x140621C00 (read). */
    void SetMotionShare(float Share, int32_t Joint) noexcept;

    /** @brief The state of the bones of a model with the same file. 0x140843D40 (read), but for a table that joins two different files. */
    void CopyState(const PhysicsBoneSet& Other) noexcept;

    int32_t GetCount(void) const noexcept { return static_cast<int32_t>(m_Bones.size()); }
    std::span<const PhysicsBone> GetBones(void) const noexcept { return m_Bones; }

private:
    void LinkParents(const Cjf& Skeleton);

    std::vector<PhysicsBone> m_Bones; // +0x18
    bool m_bIsMoved = false;          // +0x28
};

} // namespace tp::mot
