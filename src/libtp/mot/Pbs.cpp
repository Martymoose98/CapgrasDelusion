#include "libtp/mot/Pbs.h"

#include <algorithm>
#include <cstring>

#include "libtp/res/CtfTable.h"

namespace tp::mot
{

std::span<const PbsBone> ReadPbs(std::span<const uint8_t> File) noexcept
{
    static constexpr char kKind = 'i';
    static constexpr uint32_t kVersion = 0;

    const std::span<const PbsBone> Bones = res::GetCtfRecords<PbsBone>(File, kKind, kVersion);
    const bool HasWholeNames = std::all_of(Bones.begin(), Bones.end(),
                                           [](const PbsBone& Bone) { return memchr(Bone.m_Joint, '\0', PbsBone::kNameSize) != nullptr; });

    return HasWholeNames ? Bones : std::span<const PbsBone>();
}

} // namespace tp::mot
