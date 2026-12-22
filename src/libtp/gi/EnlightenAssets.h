#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace tp::gi
{

/**
 * @brief The object in the .xap of a level's lighting PACK, "<level>_gi". The type's name is retail's (0x140CC2C60), its id is measured,
 * the fields are read from 0x140713F30.
 */
struct tpGiEnlightenAsset
{
    static constexpr uint32_t kTypeId = 0x788F1BAA;

    uint32_t m_TypeId;
    uint32_t m_Unknown04[2]; // 0 in the files seen
    uint32_t m_SystemCount;
    uint32_t m_LightmapUvCount;
    uint32_t m_ProbeSetCount;
    uint32_t m_BakeKey; // the albedo asset has to have the same, or it is not used (0x1407131E0, read)

    bool IsIntact(const capgras::ByteRange&) const noexcept { return m_SystemCount == m_LightmapUvCount; }
};

static_assert(sizeof(tpGiEnlightenAsset) == 28);

/** @brief The object in the .xap of "<level>_gi_albedo". The type's name is retail's (0x140CC2C78), the rest is measured. */
struct tpGiEnlightenAlbedoAsset
{
    static constexpr uint32_t kTypeId = 0x89D772FC;

    uint32_t m_TypeId;
    uint32_t m_BakeKey;
    uint32_t m_AlbedoCount;
    xon::hash_utf8_ptr m_Name; // "param/level/<part>/<level>/enlighten/albedo"

    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept { return Bytes.ContainsText(m_Name.m_Text.Get()); }
};

static_assert(sizeof(tpGiEnlightenAlbedoAsset) == 20);

} // namespace tp::gi
