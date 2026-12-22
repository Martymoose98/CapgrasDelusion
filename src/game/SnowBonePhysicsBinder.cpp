#include "game/SnowBonePhysicsBinder.h"

#include <cmath>

using tp::K_MATH::CMatrix;

std::unique_ptr<SnowBonePhysicsBinder> SnowBonePhysicsBinder::Create(const tp::mot::Cjf& Skeleton, std::span<const tp::mot::PbsBone> Bones,
                                                                     const tp::mot::tpMotPhyBoneCollision* Collision)
{
    std::unique_ptr<SnowBonePhysicsBinder> Made(new SnowBonePhysicsBinder);

    Made->m_Manager.SetSkeleton(&Skeleton);
    Made->m_Manager.SetPhysicsBones(Bones, Collision);

    return Made->m_Manager.HasPhysics() ? std::move(Made) : nullptr;
}

/** @brief 0x14015F1A0 (read). */
static bool IsFinite(const CMatrix& Matrix) noexcept
{
    for (const auto& Row : Matrix.m_Rows)
    {
        for (const float Value : Row)
        {
            if (!isfinite(Value))
            {
                return false;
            }
        }
    }

    return true;
}

void SnowBonePhysicsBinder::Update(float Seconds, const CMatrix& Place, CModelMotionManager& Manager)
{
    if (!IsFinite(Place) || Manager.GetLocalMatrices().empty())
    {
        return;
    }

    m_Manager.SetLocalMatrices(Manager.GetLocalMatrices(), Place);
    m_Manager.UpdatePhysics(Seconds);

    for (const tp::mot::PhysicsBone& Bone : m_Manager.GetPhysicsBones().GetBones())
    {
        const int32_t Joint = Bone.GetJoint();
        Manager.ChangeLocalMatrix(Joint) = m_Manager.GetLocalMatrices()[static_cast<size_t>(Joint)];
    }
}
