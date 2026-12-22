#include "libtp/mot/CjfBinder.h"

#include <algorithm>
#include <cstring>

namespace tp::mot
{

std::vector<int32_t> FindSkinBones(const Cjf& Skeleton, const gx::tpGxMeshHead& Mesh)
{
    std::vector<int32_t> Bones;

    for (const gx::tpGxMeshHead::SkinBone& Follower : Mesh.GetSkinBones())
    {
        const int32_t Number = static_cast<int32_t>(Bones.size());
        const bool IsOfSkeleton = Follower.m_Bone == gx::tpGxMeshHead::SkinBone::kOfSkeleton && Number < Skeleton.GetBoneCount();

        Bones.push_back(IsOfSkeleton ? Number : Skeleton.FindBone(Follower.m_Name.Get()));
    }

    return Bones;
}

void CopySkinMatrices(std::span<const K_MATH::CMatrix> Source, std::span<const int32_t> Bones, std::span<gx::SkinMatrix> Result) noexcept
{
    static constexpr K_MATH::CMatrix kIdentity;

    for (size_t Index = 0; Index < Result.size(); ++Index)
    {
        const bool Exists = Index < Bones.size() && Bones[Index] >= 0 && static_cast<size_t>(Bones[Index]) < Source.size();
        const K_MATH::CMatrix& Matrix = Exists ? Source[static_cast<size_t>(Bones[Index])] : kIdentity;

        memcpy(Result[Index].m_Rows, Matrix.m_Rows, sizeof(Result[Index].m_Rows));
    }
}

bool CjfBinder::Bind(const gx::tpGxMeshHead& Mesh)
{
    m_Bones.clear();

    if (m_Manager.GetSkeleton() == nullptr || Mesh.GetSkinBones().empty())
    {
        return false;
    }

    m_Bones = FindSkinBones(*m_Manager.GetSkeleton(), Mesh);

    return std::none_of(m_Bones.begin(), m_Bones.end(), [](int32_t Bone) { return Bone == Cjf::kNoBone; });
}

void CjfBinder::Update(std::span<gx::SkinMatrix> Bones)
{
    m_Matrices = m_Manager.GetSkinMatrices();
    CopySkinMatrices(m_Matrices, m_Bones, Bones);
}

int32_t CjfBinder::FindBone(const char* Name) const noexcept
{
    return m_Manager.GetSkeleton() != nullptr ? m_Manager.GetSkeleton()->FindBone(Name) : Cjf::kNoBone;
}

K_MATH::CMatrix CjfBinder::GetBoneMatrix(int32_t Bone) const noexcept
{
    return Bone >= 0 && static_cast<size_t>(Bone) < m_Matrices.size() ? m_Matrices[static_cast<size_t>(Bone)] : K_MATH::CMatrix();
}

int32_t CjfBinder::GetBoneCount(void) const noexcept
{
    return m_Manager.GetSkeleton() != nullptr ? m_Manager.GetSkeleton()->GetBoneCount() : 0;
}

} // namespace tp::mot
