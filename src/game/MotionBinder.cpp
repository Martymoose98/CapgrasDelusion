#include "game/MotionBinder.h"

#include <algorithm>

#include "libtp/mot/CjfBinder.h"

using tp::mot::Cjf;

bool MotionBinder::Bind(const tp::gx::tpGxMeshHead& Mesh)
{
    m_Bones.clear();

    if (m_Manager.GetSkeleton() == nullptr || Mesh.GetSkinBones().empty())
    {
        return false;
    }

    for (const tp::gx::tpGxMeshHead::SkinBone& Follower : Mesh.GetSkinBones())
    {
        m_Bones.push_back(FindBone(Follower.m_Name.Get()));
    }

    return std::none_of(m_Bones.begin(), m_Bones.end(), [](int32_t Bone) { return Bone == Cjf::kNoBone; });
}

void MotionBinder::Update(std::span<tp::gx::SkinMatrix> Bones)
{
    m_Matrices = m_Manager.GetSkinMatrices();
    tp::mot::CopySkinMatrices(m_Matrices, m_Bones, Bones);
}

int32_t MotionBinder::FindBone(const char* Name) const noexcept
{
    return m_Manager.GetSkeleton() != nullptr ? m_Manager.GetSkeleton()->FindBone(Name) : Cjf::kNoBone;
}

tp::K_MATH::CMatrix MotionBinder::GetBoneMatrix(int32_t Bone) const noexcept
{
    return Bone >= 0 && static_cast<size_t>(Bone) < m_Matrices.size() ? m_Matrices[static_cast<size_t>(Bone)] : tp::K_MATH::CMatrix();
}

int32_t MotionBinder::GetBoneCount(void) const noexcept
{
    return m_Manager.GetSkeleton() != nullptr ? m_Manager.GetSkeleton()->GetBoneCount() : 0;
}
