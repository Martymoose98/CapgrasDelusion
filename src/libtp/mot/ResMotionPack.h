#pragma once

#include <cstdint>
#include <vector>

#include "libtp/fnd/Hash.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/Resource.h"

namespace tp::mot
{

/**
 * @brief The start of a CMF, Cavia's motion of one skeleton. Read as far as 0x140850640 goes, the rest is not taken apart yet; the names
 * are ours.
 */
struct CmfHeader
{
    static constexpr uint8_t kFirstVersionWithNames = 3;
    static constexpr uint32_t kNameSize = 64;
    static constexpr uint32_t kBoneNameSize = 32;

    char m_Magic[3]; // "CMF"
    uint8_t m_Version;
    uint16_t m_Unknown04;
    uint16_t m_BoneCount;
    uint32_t m_Unknown08;
    char m_Name[kNameSize];
    uint8_t m_Unknown4C[84];
    uint32_t m_BoneNames; // from the start of the CMF, 32 bytes each; from version 3 on
};

static_assert(sizeof(CmfHeader) == 0xA4);

/** @brief A .cmfl of a loaded PACK: motions, one a part of a KPK. Class name from RTTI (vtable 0x140CE9968). */
class ResMotionPack final : public res::Resource
{
public:
    /** @brief Finds the names of the bones that each motion moves. 0x140850640 (read). */
    void Init(void) override;
    void Release(void) override { m_BoneNames.clear(); }

    int32_t GetMotionCount(void) const noexcept { return m_File.GetCount(); }

    /** @brief A motion, or null for an empty part or one that is no CMF. */
    const CmfHeader* GetMotion(int32_t Index) const noexcept;

    /** @brief The names of a motion's bones; none before version 3, whose motions go by the bones' numbers. */
    const std::vector<fnd::HashTextPtr>& GetBoneNames(int32_t Index) const { return m_BoneNames[static_cast<size_t>(Index)]; }

private:
    res::Kpk m_File;                                         // +0xC8
    std::vector<std::vector<fnd::HashTextPtr>> m_BoneNames;  // +0xD0
};

} // namespace tp::mot
