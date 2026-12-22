#include "libtp/mot/ResMotionPack.h"

#include "capgras/Log.h"

namespace tp::mot
{

void ResMotionPack::Init(void)
{
    m_File = res::Kpk(GetHeader());

    if (!m_File.IsValid())
    {
        capgras::Log("%s is a damaged motion file", GetName());
        return;
    }

    m_BoneNames.assign(static_cast<size_t>(GetMotionCount()), {});

    for (int32_t Index = 0; Index < GetMotionCount(); ++Index)
    {
        const Cmf Motion = GetMotion(Index);

        if (!Motion.IsValid() && !m_File.GetBytes(Index).empty())
        {
            capgras::Log("%s: motion %d is damaged", GetName(), Index);
        }

        for (int32_t Track = 0; Track < Motion.GetTrackCount() && Motion.GetTrackName(Track) != nullptr; ++Track)
        {
            m_BoneNames[static_cast<size_t>(Index)].emplace_back(Motion.GetTrackName(Track));
        }
    }
}

void ResMotionPack::Release(void)
{
    m_File = res::Kpk();
    m_BoneNames.clear();
}

} // namespace tp::mot
