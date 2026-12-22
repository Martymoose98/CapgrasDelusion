#pragma once

#include "capgras/Log.h"
#include "libtp/mot/Pbc.h"
#include "libtp/res/Resource.h"

namespace tp::mot
{

/** @brief A .pbc of a loaded PACK: what keeps the swinging bones out. Class name from RTTI (vtable 0x140CE8FC8). */
class ResPBC final : public res::Resource
{
public:
    /** @brief 0x140846F10 (read), which only looks at the type. */
    void Init(void) override
    {
        m_pData = ReadPbc(GetHeader());

        if (m_pData == nullptr)
        {
            capgras::Log("%s is damaged", GetName());
        }
    }

    void Release(void) override { m_pData = nullptr; }

    const tpMotPhyBoneCollision* GetData(void) const noexcept { return m_pData; }

private:
    const tpMotPhyBoneCollision* m_pData = nullptr; // +0xC8
};

} // namespace tp::mot
