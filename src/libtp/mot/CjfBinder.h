#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "libtp/gx/IMotionBinder.h"
#include "libtp/mot/CMotionManagerBase.h"

namespace tp::mot
{

/** @brief The bones of a skeleton for each skin bone of a mesh, or Cjf::kNoBone. 0x1408534F0 (read). */
std::vector<int32_t> FindSkinBones(const Cjf& Skeleton, const gx::tpGxMeshHead& Mesh);

/** @brief The matrices of those bones as the shaders take them. Inlined in 0x140853670 and 0x1403D1260 (read). */
void CopySkinMatrices(std::span<const K_MATH::CMatrix> Source, std::span<const int32_t> Bones, std::span<gx::SkinMatrix> Result) noexcept;

/** @brief Brings the pose of a CMotionManagerBase to a mesh. Class name from RTTI (vtable 0x140CE8678). */
class CjfBinder final : public gx::IMotionBinder
{
public:
    explicit CjfBinder(CMotionManagerBase& Manager) noexcept : m_Manager(Manager) {}

    /** @brief 0x1408534F0 (read). */
    bool Bind(const gx::tpGxMeshHead& Mesh) override;

    /** @brief 0x140853670 (read). */
    void Update(std::span<gx::SkinMatrix> Bones) override;

    /** @brief 0x1408538B0 (read). */
    int32_t FindBone(const char* Name) const noexcept override;

    /** @brief 0x1403D1470 (read). It takes from the rest pose to the world, as those of Update. */
    K_MATH::CMatrix GetBoneMatrix(int32_t Bone) const noexcept override;

    /** @brief 0x1408538E0 (read). */
    int32_t GetBoneCount(void) const noexcept override;

private:
    CMotionManagerBase& m_Manager;           // +0x10
    std::vector<K_MATH::CMatrix> m_Matrices; // +0x28
    std::vector<int32_t> m_Bones;            // +0x38
};

} // namespace tp::mot
