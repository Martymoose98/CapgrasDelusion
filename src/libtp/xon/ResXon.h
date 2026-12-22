#pragma once

#include "libtp/res/ResourcePack.h"
#include "libtp/xon/Bxon.h"

namespace tp::xon
{

/** @brief A .bxon file of a loaded PACK. Class name from RTTI. */
class ResXon final : public res::Resource
{
public:
    void Init(void) override {}
    void Release(void) override {}

    /** @brief The payload as a T, or null when the document is of another type or too short. */
    template <typename T>
    const T* GetPayload(void) const noexcept
    {
        const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

        return IsBxon(Bytes, GetHeader().data(), sizeof(T)) ? reinterpret_cast<const BxonHeader*>(GetHeader().data())->GetPayload<T>()
                                                            : nullptr;
    }
};

/** @brief The payload of param/common/boot's xonid.bxon: enumerations by name. The type name and id are retail's (0x1407CD670). */
struct tpXonIDEnumDataBundle
{
    static constexpr uint32_t kTypeId = 0x05CE63E5;

    uint32_t m_Count;
    fnd::RelPtr<uint8_t> m_Entries; // 28 bytes each, the first four a hash (0x1407CD460, read)
};

static_assert(sizeof(tpXonIDEnumDataBundle) == 8);

} // namespace tp::xon
