#pragma once

#include <vector>

#include "libtp/fnd/Hash.h"
#include "libtp/mot/Cjf.h"
#include "libtp/res/Resource.h"

namespace tp::mot
{

/** @brief A .cjf of a loaded PACK: the skeleton of the mesh beside it. Class name from RTTI (vtable 0x140CEBFB8). */
class ResCJF final : public res::Resource
{
public:
    /** @brief Names the bones by their hashes. 0x14086F520 (read). */
    void Init(void) override;

    /** @brief 0x14086F660 (inferred). */
    void Release(void) override;

    const Cjf& GetSkeleton(void) const noexcept { return m_Skeleton; }
    const std::vector<fnd::HashTextPtr>& GetBoneNames(void) const noexcept { return m_BoneNames; }

private:
    Cjf m_Skeleton;                            // +0xC8, in retail the start of the file
    std::vector<fnd::HashTextPtr> m_BoneNames; // +0xD0
};

} // namespace tp::mot
