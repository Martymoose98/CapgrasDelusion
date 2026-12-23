#pragma once

#include <memory>
#include <span>

#include "libtp/res/CtfTable.h"
#include "libtp/res/Resource.h"

/** @brief .ctfl and .ctf: a table of the older engine. Class name from RTTI (vtable 0x140C86E48). Nothing is done with it before it is read. */
class ResCTFL final : public tp::res::Resource
{
public:
    static std::unique_ptr<tp::res::Resource> Create(void) { return std::make_unique<ResCTFL>(); }

    void Init(void) override {}
    void Release(void) override {}

    /**
     * @brief The rows, or none when the table is another one. The files are of two kinds, 0 and 'g', and retail does not look: 0x1403460C0
     * (read).
     */
    template <typename Record>
    std::span<const Record> GetRecords(uint32_t Version) const noexcept
    {
        return tp::res::GetCtfRecords<Record>(GetHeader(), Version);
    }
};
