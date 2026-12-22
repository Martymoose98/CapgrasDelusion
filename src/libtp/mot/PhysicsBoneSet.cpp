#include "libtp/mot/PhysicsBoneSet.h"

#include <algorithm>

#include "libtp/mot/CMotionManagerBase.h"

namespace tp::mot
{

static constexpr float kMotionAlone = 1.0f;
static constexpr float kPhysicsAlone = 0.0f;

void PhysicsBoneSet::Bind(std::span<const PbsBone> Records, const CMotionManagerBase& Manager)
{
    const Cjf* pSkeleton = Manager.GetSkeleton();
    m_Bones.clear();

    if (pSkeleton == nullptr)
    {
        return;
    }

    for (const PbsBone& Record : Records)
    {
        const int32_t Joint = pSkeleton->FindBone(Record.m_Joint);

        if (Joint >= 0)
        {
            m_Bones.emplace_back(Record, Joint, Record.m_Length > 0.0f ? Record.m_Length : pSkeleton->GetLength(Joint));
        }
    }

    LinkParents(*pSkeleton);
    Reset(Manager);
}

bool PhysicsBoneSet::Replace(const PbsBone& Record, const CMotionManagerBase& Manager) noexcept
{
    const int32_t Joint = Manager.GetSkeleton() != nullptr ? Manager.GetSkeleton()->FindBone(Record.m_Joint) : Cjf::kNoBone;
    const auto Found = std::find_if(m_Bones.begin(), m_Bones.end(), [Joint](const PhysicsBone& Bone) { return Bone.GetJoint() == Joint; });

    if (Joint < 0 || Found == m_Bones.end())
    {
        return false;
    }

    PbsBone Changed = Record;
    Changed.m_Axis = Record.m_Axis != 0 ? Record.m_Axis : Found->GetAxisNumber();
    PhysicsBone Made(Changed, Joint, Record.m_Length > 0.0f ? Record.m_Length : Manager.GetSkeleton()->GetLength(Joint));
    Made.TakePlaceOf(*Found);
    *Found = Made;

    if (!Manager.GetLocalMatrices().empty())
    {
        Found->Reset(Manager);
    }

    return true;
}

void PhysicsBoneSet::SetHasFloor(bool Value) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        Bone.SetHasFloor(Value);
    }
}

/**
 * @brief Finds the chain of swinging bones above each one. A chain that forks gives its shared bones the length of the branch that comes
 * last in the file. 0x140848070 with 0x14084B480 (read).
 */
void PhysicsBoneSet::LinkParents(const Cjf& Skeleton)
{
    const auto FindParent = [&](const PhysicsBone& Bone) -> PhysicsBone*
    {
        const int32_t Joint = Skeleton.GetParent(Bone.GetJoint());
        const auto Found =
            std::find_if(m_Bones.begin(), m_Bones.end(), [Joint](const PhysicsBone& Other) { return Other.GetJoint() == Joint; });

        return Joint >= 0 && Found != m_Bones.end() ? &*Found : nullptr;
    };

    std::vector<PhysicsBone*> Chain;

    for (PhysicsBone& Bone : m_Bones)
    {
        Chain.clear();

        for (PhysicsBone* pNext = &Bone; pNext != nullptr; pNext = FindParent(*pNext))
        {
            Chain.push_back(pNext);
        }

        const int32_t Length = static_cast<int32_t>(Chain.size());

        for (int32_t Index = 0; Index < Length; ++Index)
        {
            Chain[static_cast<size_t>(Index)]->SetPlaceInChain(Length - 1 - Index, Length);
        }
    }
}

void PhysicsBoneSet::Update(float Seconds, CMotionManagerBase& Manager, CPhysicalBoneCollision* Collision)
{
    if (m_Bones.empty())
    {
        return;
    }

    if (Collision != nullptr)
    {
        Collision->UpdateShapes(Manager);
    }

    for (PhysicsBone& Bone : m_Bones)
    {
        Bone.Update(Seconds, Manager, Collision, m_bIsMoved);
    }

    m_bIsMoved = false;
}

void PhysicsBoneSet::Reset(const CMotionManagerBase& Manager) noexcept
{
    // Before the first pose retail hangs them on whatever is in the memory.
    if (Manager.GetLocalMatrices().empty())
    {
        return;
    }

    for (PhysicsBone& Bone : m_Bones)
    {
        if (Bone.GetHoldCount() <= 0)
        {
            Bone.Reset(Manager);
        }
    }
}

void PhysicsBoneSet::ResetAndUpdate(CMotionManagerBase& Manager, const CPhysicalBoneCollision* Collision)
{
    for (PhysicsBone& Bone : m_Bones)
    {
        Bone.ResetToRest(Manager);
        Bone.Update(0.0f, Manager, Collision, false);
    }
}

void PhysicsBoneSet::AddWind(const K_MATH::CVector& AtStart, const K_MATH::CVector& AtEnd, math::XorShift128& Random,
                             float Unevenness) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        Bone.AddWind(AtStart, AtEnd, Random, Unevenness);
    }
}

void PhysicsBoneSet::SetWindResponse(float Response, int32_t Joint) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        if (Joint < 0 || Bone.GetJoint() == Joint)
        {
            Bone.SetWindResponse(Response);
        }
    }
}

void PhysicsBoneSet::FadeToMotion(float Seconds) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        if (Bone.GetHoldCount() <= 0)
        {
            Bone.GetMotionShare().Start(kMotionAlone, Seconds);
        }
    }
}

void PhysicsBoneSet::FadeToPhysics(float Seconds, int32_t Joint) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        // For a joint of its own retail does not ask whether the bone was copied just now.
        if (Joint < 0 ? Bone.GetHoldCount() <= 0 : Bone.GetJoint() == Joint)
        {
            Bone.GetMotionShare().Start(kPhysicsAlone, Seconds);
        }
    }
}

void PhysicsBoneSet::SetMotionShare(float Share, int32_t Joint) noexcept
{
    for (PhysicsBone& Bone : m_Bones)
    {
        if (Bone.GetJoint() == Joint)
        {
            Bone.GetMotionShare().Start(Share, 0.0f);
        }
    }
}

void PhysicsBoneSet::CopyState(const PhysicsBoneSet& Other) noexcept
{
    const size_t Count = std::min(m_Bones.size(), Other.m_Bones.size());

    for (size_t Index = 0; Index < Count; ++Index)
    {
        m_Bones[Index].CopyState(Other.m_Bones[Index]);
    }
}

} // namespace tp::mot
