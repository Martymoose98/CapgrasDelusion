#pragma once

#include <cstdint>
#include <vector>

#include "libtp/fnd/Hash.h"
#include "libtp/mot/Cmf.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/Resource.h"

namespace tp::mot
{

/** @brief A .cmfl of a loaded PACK: motions, one a part of a KPK. Class name from RTTI (vtable 0x140CE9968). */
class ResMotionPack final : public res::Resource
{
public:
    /** @brief Finds the names of the bones that each motion moves. 0x140850640 (read). */
    void Init(void) override;
    void Release(void) override;

    int32_t GetMotionCount(void) const noexcept { return m_File.GetCount(); }

    /** @brief The package itself, as CMotionManagerBase takes it. */
    const res::Kpk& GetPackage(void) const noexcept { return m_File; }

    /** @brief A motion with all its tracks checked; no motion for an empty part or one that is no CMF. */
    Cmf GetMotion(int32_t Index) const noexcept { return Cmf(m_File.GetBytes(Index)); }

    /** @brief The names of a motion's bones; none before version 3, whose motions go by the bones' numbers. */
    const std::vector<fnd::HashTextPtr>& GetBoneNames(int32_t Index) const { return m_BoneNames[static_cast<size_t>(Index)]; }

private:
    res::Kpk m_File;                                        // +0xC8
    std::vector<std::vector<fnd::HashTextPtr>> m_BoneNames; // +0xD0
};

} // namespace tp::mot
