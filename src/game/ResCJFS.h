#pragma once

#include <memory>

#include "capgras/Log.h"
#include "libtp/mot/Cjf.h"
#include "libtp/res/Resource.h"

/**
 * @brief .cjfs: a skeleton for a new mesh that is moved by an old model, taken in place of the one in the .mdvl. The same format as a .cjf,
 * but its bones may come before their parents, and it may have many roots. Class name from RTTI (vtable 0x140C86C88).
 */
class ResCJFS final : public tp::res::Resource
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResCJFS>(); }

    /** @brief 0x140665E70 (read), which only keeps the file's address. */
    void Init(void) override
    {
        m_Skeleton = tp::mot::Cjf(GetHeader());

        if (!m_Skeleton.IsValid())
        {
            capgras::Log("%s is a damaged skeleton", GetName());
        }
    }

    void Release(void) override { m_Skeleton = tp::mot::Cjf(); }

    const tp::mot::Cjf& GetSkeleton(void) const noexcept { return m_Skeleton; }

private:
    tp::mot::Cjf m_Skeleton; // +0xC8, in retail the start of the file
};
