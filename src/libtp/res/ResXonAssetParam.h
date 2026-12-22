#pragma once

#include <cstdint>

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
 * @brief A .xap of a loaded PACK. Class name and base from RTTI (vtable 0x140CEC398). Retail's Init, 0x1408705C0, also makes an
 * object of the asset's class (a tp::res::Asset) out of it (inferred); ours only hands out the document.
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

        if (!xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpXonAssetHeader)))
        {
            return nullptr;
        }

        const auto* Header = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpXonAssetHeader>();
        const uint32_t Count = Header != nullptr ? Header->m_ObjectCount : 0;

        if (Count == 0 || !Bytes.ContainsArray(Header->m_Objects.Get(), Count))
        {
            return nullptr;
        }

        for (uint32_t Index = 0; Index < Count; ++Index)
        {
            const uint32_t* TypeId = Header->m_Objects.Get()[Index].Get();

            if (Bytes.Contains(TypeId, sizeof(T)) && *TypeId == T::kTypeId)
            {
                const T* Object = reinterpret_cast<const T*>(TypeId);

                return Object->IsIntact(Bytes) ? Object : nullptr;
            }
        }

        return nullptr;
    }
};

} // namespace tp::res
