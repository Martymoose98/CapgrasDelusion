#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/res/Resource.h"
#include "libtp/xon/Bxon.h"

namespace tp::fwk
{

/** @brief One command of an action: a type, and behind it the fields that the type has. The names of the fields are ours. */
struct ActionCommand
{
    uint32_t m_Type;

    /** @brief The fields of a type, which begin with a copy of m_Type. */
    template <typename T>
    const T& As(void) const noexcept
    {
        return *reinterpret_cast<const T*>(this);
    }
};

/** @brief Commands that are carried out one after the other under one name. 24 bytes, read in 0x14004D8D0 and 0x14004DC70. */
struct ActionCommandList
{
    xon::hash_utf8_ptr m_Name;
    xon::hash_utf8_ptr m_WhenOver; // the list to be carried out at its end, or none
    uint32_t m_Count;
    fnd::RelPtr<fnd::RelPtr<ActionCommand>> m_Commands;
};

static_assert(sizeof(ActionCommandList) == 24);

/** @brief The payload of a .bact file. The type name and id are the file's. */
struct ActionCommandParam
{
    static constexpr uint32_t kTypeId = 0x241DA0EF;

    uint32_t m_Count;
    fnd::RelPtr<ActionCommandList> m_Lists; // by hash
};

/** @brief .bact: what a character's actions consist of. Class name from RTTI (vtable 0x140D4ED30). */
class ResActionCommand final : public res::Resource
{
public:
    void Init(void) override;
    void Release(void) override { m_pParam = nullptr; }

    /** @brief A list by the hash of its name, or null. Inlined in 0x14004E0B0 (read). */
    const ActionCommandList* Find(uint32_t Hash) const noexcept;

    /** @brief What the file holds, or null when it is damaged. */
    const ActionCommandParam* GetParam(void) const noexcept { return m_pParam; }

private:
    static bool IsWhole(const ActionCommandParam& Param, const capgras::ByteRange& Bytes) noexcept;

    const ActionCommandParam* m_pParam = nullptr;
};

} // namespace tp::fwk
