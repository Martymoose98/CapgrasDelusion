#include "game/PhysicsBoneParam.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"

namespace snow
{

using Package = physics_bone_param_package;

/** @brief Retail goes through the sorted list from its start and stops at the first hash that is not smaller. */
template <typename Entry>
static const Entry* FindModel(std::span<const Entry> Entries, const char* Name) noexcept
{
    const uint32_t Hash = tp::fnd::HashText(Name);
    const auto Found = std::find_if(Entries.begin(), Entries.end(), [Hash](const Entry& Next) { return Next.m_Model.m_Hash >= Hash; });

    return Found != Entries.end() && Found->m_Model.m_Hash == Hash ? &*Found : nullptr;
}

const Package::ChainModel* Package::FindChainModel(const char* Name) const noexcept { return FindModel(m_ChainModels.Get(), Name); }
const Package::BoneModel* Package::FindBoneModel(const char* Name) const noexcept { return FindModel(m_BoneModels.Get(), Name); }

const Package::Sheathe* Package::FindSheathe(const char* Name) const noexcept
{
    const uint32_t Hash = tp::fnd::HashText(Name);
    const std::span<const Sheathe> Sheathes = m_Sheathes.Get();
    const auto Found = std::find_if(Sheathes.begin(), Sheathes.end(), [Hash](const Sheathe& Next) { return Next.m_Name.m_Hash == Hash; });

    return Found != Sheathes.end() ? &*Found : nullptr;
}

tp::mot::PbsBone Package::Sheathe::MakeBone(const char* Joint) const noexcept
{
    tp::mot::PbsBone Bone = {};
    strncpy_s(Bone.m_Joint, Joint, _TRUNCATE);
    Bone.m_bHangsAlongAxis = m_bHangsAlongAxis;
    Bone.m_AnimationWeight = m_MotionShare;
    Bone.m_Stiffness = m_Stiffness;
    Bone.m_Damping = m_Damping;
    Bone.m_LimitMin2 = m_LimitMin2;
    Bone.m_LimitMax2 = m_LimitMax2;
    Bone.m_LimitMin3 = m_LimitMin3;
    Bone.m_LimitMax3 = m_LimitMax3;
    Bone.m_bHalfSphere = m_bHalfSphere;
    Bone.m_Bounce = m_Bounce;
    Bone.m_StretchRatio = m_Stretch;
    Bone.m_StretchSpring = m_StretchSpring;
    Bone.m_StretchDamping = m_StretchDamping;
    Bone.m_StretchMode = static_cast<tp::mot::PbsBone::StretchMode>(m_StretchEffect);
    Bone.m_StretchPower = m_StretchPower;
    Bone.m_Length = m_Length;
    Bone.m_MaxFollow = m_Slack;

    return Bone;
}

static bool IsInside(const capgras::ByteRange& Bytes, const tp::fnd::RelPtr<char>& Text) noexcept
{
    return Text.Get() == nullptr || Bytes.ContainsText(Text.Get());
}

static bool IsInside(const capgras::ByteRange& Bytes, const tp::xon::hash_utf8_ptr& Name) noexcept { return IsInside(Bytes, Name.m_Text); }

static bool IsInside(const capgras::ByteRange& Bytes, const Package::Shape& Shape) noexcept
{
    return IsInside(Bytes, Shape.m_Name) && IsInside(Bytes, Shape.m_Joint) && IsInside(Bytes, Shape.m_OtherJoint);
}

template <typename Record>
    requires requires(const Record& Entry) { Entry.m_Joint.m_Hash; }
static bool IsInside(const capgras::ByteRange& Bytes, const Record& Entry) noexcept
{
    return IsInside(Bytes, Entry.m_Joint);
}

static bool IsInside(const capgras::ByteRange& Bytes, const Package::Sheathe& Entry) noexcept { return IsInside(Bytes, Entry.m_Name); }

template <typename Record>
static bool IsInside(const capgras::ByteRange& Bytes, const ParamList<Record>& List) noexcept;

static bool IsInside(const capgras::ByteRange& Bytes, const Package::Motion& Entry) noexcept
{
    return IsInside(Bytes, Entry.m_Motion) && IsInside(Bytes, Entry.m_Joints);
}

static bool IsInside(const capgras::ByteRange& Bytes, const Package::ChainModel& Entry) noexcept
{
    return IsInside(Bytes, Entry.m_Model) && IsInside(Bytes, Entry.m_Shapes) && IsInside(Bytes, Entry.m_Joints) &&
           IsInside(Bytes, Entry.m_Motions);
}

static bool IsInside(const capgras::ByteRange& Bytes, const Package::BoneModel& Entry) noexcept
{
    return IsInside(Bytes, Entry.m_Model) && IsInside(Bytes, Entry.m_Joints) && IsInside(Bytes, Entry.m_Motions);
}

template <typename Record>
static bool IsInside(const capgras::ByteRange& Bytes, const ParamList<Record>& List) noexcept
{
    const std::span<const Record> Records = List.Get();

    return List.m_Count >= 0 && Bytes.ContainsArray(Records.data(), static_cast<uint32_t>(Records.size())) &&
           std::all_of(Records.begin(), Records.end(), [&Bytes](const Record& Next) { return IsInside(Bytes, Next); });
}

bool Package::IsIntact(std::span<const uint8_t> File) const noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    return Bytes.Contains(this, sizeof(*this)) && IsInside(Bytes, m_ChainModels) && IsInside(Bytes, m_BoneModels) &&
           IsInside(Bytes, m_Sheathes);
}

} // namespace snow
