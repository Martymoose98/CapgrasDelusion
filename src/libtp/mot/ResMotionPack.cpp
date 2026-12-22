#include "libtp/mot/ResMotionPack.h"

#include <cstring>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"

namespace tp::mot
{

static constexpr char kCmfMagic[3] = { 'C', 'M', 'F' };

const CmfHeader* ResMotionPack::GetMotion(int32_t Index) const noexcept
{
    const std::span<const uint8_t> Part = m_File.GetBytes(Index);
    const auto* Motion = reinterpret_cast<const CmfHeader*>(Part.data());

    return Part.size() >= sizeof(CmfHeader) && memcmp(Motion->m_Magic, kCmfMagic, sizeof(kCmfMagic)) == 0 ? Motion : nullptr;
}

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
        const CmfHeader* Motion = GetMotion(Index);

        if (Motion == nullptr || Motion->m_Version < CmfHeader::kFirstVersionWithNames)
        {
            continue;
        }

        const capgras::ByteRange Bytes(Motion, m_File.GetSize(Index));
        const char* Names = reinterpret_cast<const char*>(Motion) + Motion->m_BoneNames;

        if (!Bytes.Contains(Names, uint64_t{ CmfHeader::kBoneNameSize } * Motion->m_BoneCount))
        {
            capgras::Log("%s: motion %d has its bones' names outside the file", GetName(), Index);
            continue;
        }

        std::vector<fnd::HashTextPtr>& BoneNames = m_BoneNames[static_cast<size_t>(Index)];

        for (uint32_t Bone = 0; Bone < Motion->m_BoneCount; ++Bone, Names += CmfHeader::kBoneNameSize)
        {
            BoneNames.push_back(Bytes.ContainsText(Names) ? fnd::HashTextPtr(Names) : fnd::HashTextPtr());
        }
    }
}

} // namespace tp::mot
