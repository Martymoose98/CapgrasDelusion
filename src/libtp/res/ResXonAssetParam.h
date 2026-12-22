#pragma once

#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/res/Resource.h"
#include "libtp/xon/Bxon.h"

namespace tp::res
{

/** @brief The payload of a .xap, the public face of every PACK. The type name and id are retail's (0x14086F4E9, read). */
struct tpXonAssetHeader
{
    static constexpr uint32_t kTypeId = 0x38FB29F0;

    /** @brief Another PACK the objects use. */
    struct Reference
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_Flags_maybe; // 0 or, rarely, 1, like the PACK's imports
    };

    uint32_t m_ObjectCount;
    fnd::RelPtr<fnd::RelPtr<uint32_t>> m_Objects; // each object begins with the id of its type
    uint32_t m_ReferenceCount;
    fnd::RelPtr<Reference> m_References;
};

static_assert(sizeof(tpXonAssetHeader) == 16);

/**
 * @brief A .xap of a loaded PACK. Class name and base from RTTI (vtable 0x140CEC398). The PACK makes its tp::res::Asset out of it.
 */
class ResXonAssetParam final : public Resource
{
public:
    void Init(void) override {}
    void Release(void) override {}

    /** @brief The first object in it that is a T and lies inside the file, or null. Ours; T has a kTypeId and an IsIntact. */
    template <typename T>
    const T* FindObject(void) const noexcept
    {
        const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

        for (const fnd::RelPtr<uint32_t>& Pointer : GetObjects())
        {
            const uint32_t* TypeId = Pointer.Get();

            if (Bytes.Contains(TypeId, sizeof(T)) && *TypeId == T::kTypeId)
            {
                const T* Object = reinterpret_cast<const T*>(TypeId);

                return Object->IsIntact(Bytes) ? Object : nullptr;
            }
        }

        return nullptr;
    }

    /** @brief The type of the first object, which decides the PACK's asset; 0 without one. 0x1408705C0 (read). */
    uint32_t GetFirstTypeId(void) const noexcept
    {
        const std::span<const fnd::RelPtr<uint32_t>> Objects = GetObjects();
        const uint32_t* TypeId = !Objects.empty() ? Objects.front().Get() : nullptr;

        return capgras::ByteRange(GetHeader().data(), GetHeader().size()).Contains(TypeId, sizeof(uint32_t)) ? *TypeId : 0;
    }

private:
    /** @brief The table of the objects; empty for a damaged file. Ours. */
    std::span<const fnd::RelPtr<uint32_t>> GetObjects(void) const noexcept
    {
        const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

        if (!xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpXonAssetHeader)))
        {
            return {};
        }

        const auto* Header = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpXonAssetHeader>();

        if (Header == nullptr || !Bytes.ContainsArray(Header->m_Objects.Get(), Header->m_ObjectCount))
        {
            return {};
        }

        return { Header->m_Objects.Get(), Header->m_ObjectCount };
    }
};

} // namespace tp::res
