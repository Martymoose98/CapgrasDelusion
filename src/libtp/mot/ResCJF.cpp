#include "libtp/mot/ResCJF.h"

#include "capgras/Log.h"

namespace tp::mot
{

void ResCJF::Init(void)
{
    m_Skeleton = Cjf(GetHeader());

    if (!m_Skeleton.IsValid())
    {
        capgras::Log("%s is a damaged skeleton", GetName());
        return;
    }

    for (int32_t Bone = 0; Bone < m_Skeleton.GetBoneCount(); ++Bone)
    {
        m_BoneNames.emplace_back(m_Skeleton.GetBoneName(Bone));
    }
}

void ResCJF::Release(void)
{
    m_Skeleton = Cjf();
    m_BoneNames.clear();
}

} // namespace tp::mot
