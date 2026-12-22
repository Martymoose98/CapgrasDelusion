#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "game/CModelMotionManager.h"
#include "libtp/gx/IMotionBinder.h"

/** @brief Brings the pose of a model of the older engine to a mesh of the new one. Class name from RTTI (vtable 0x140B9D5A8). */
class MotionBinder final : public tp::gx::IMotionBinder
{
public:
    explicit MotionBinder(CModelMotionManager& Manager) noexcept : m_Manager(Manager) {}

    /** @brief Goes by the bones' names alone. 0x1403D1100 (read). */
    bool Bind(const tp::gx::tpGxMeshHead& Mesh) override;

    /** @brief 0x1403D1260 (read). */
    void Update(std::span<tp::gx::SkinMatrix> Bones) override;

    /** @brief 0x1403D1430 (read). */
    int32_t FindBone(const char* Name) const noexcept override;

    /** @brief 0x1403D1470 (read). */
    tp::K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept override;

    /** @brief 0x1403D1460 (read). */
    int32_t GetBoneCount(void) const noexcept override;

private:
    CModelMotionManager& m_Manager;              // +0x10
    std::vector<tp::K_MATH::CMatrix> m_Matrices; // +0x28
    std::vector<int32_t> m_Bones;                // +0x38
};
