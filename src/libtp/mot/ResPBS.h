#pragma once

#include <span>

#include "capgras/Log.h"
#include "libtp/mot/Pbs.h"
#include "libtp/res/Resource.h"

namespace tp::mot
{

/** @brief A .pbs of a loaded PACK: the swinging bones of the model beside it. Class name from RTTI (vtable 0x140CE8F58). */
class ResPBS final : public res::Resource
{
public:
    /** @brief Retail does nothing here and gives the file as it is to 0x1408447C0 (read); ours checks it once. */
    void Init(void) override
    {
        m_Bones = ReadPbs(GetHeader());

        if (m_Bones.empty())
        {
            capgras::Log("%s has no swinging bones", GetName());
        }
    }

    void Release(void) override { m_Bones = {}; }

    std::span<const PbsBone> GetBones(void) const noexcept { return m_Bones; }

private:
    std::span<const PbsBone> m_Bones;
};

} // namespace tp::mot
