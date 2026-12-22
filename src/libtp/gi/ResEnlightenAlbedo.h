#pragma once

#include "libtp/gi/AlbedoMap.h"
#include "libtp/res/Resource.h"

namespace tp::gi
{

/** @brief An .albedo of a loaded PACK. Class name from RTTI (vtable 0x140CC2E00). */
class ResEnlightenAlbedo final : public res::Resource
{
public:
    void Init(void) override { m_pMap = AlbedoMap::Open(GetHeader()); }
    void Release(void) override { m_pMap = nullptr; }

    /** @brief Null for a damaged file. */
    const AlbedoMap* GetMap(void) const noexcept { return m_pMap; }

private:
    const AlbedoMap* m_pMap = nullptr;
};

} // namespace tp::gi
