#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/gx/SceneLight.h"
#include "libtp/res/Asset.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

/**
 * @brief The light of a sky or of a room ("bg/skylight/..."), as the object in that PACK's .xap. The type's name is retail's (0x140CEBDC0),
 * its id is measured, the fields are read from tp::gx::AssetSkylight's initialisation, 0x1407F0600.
 */
struct tpGxSkyLight
{
    static constexpr uint32_t kTypeId = 0x652A18DC;

    uint32_t m_TypeId;
    xon::hash_utf8_ptr m_Diffuse;  // *.d.rtex; many have none
    xon::hash_utf8_ptr m_Specular; // *.s.rtex
    K_MATH::CVector m_Harmonics[SceneSkyLight::kHarmonicCount];
    // More numbers follow, which are 0 in the files seen and which retail does not read.

    /** @brief Names may be missing. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxSkyLight) == 128);

/** @brief A sky's light: two cube maps and nine numbers a colour. Class name from RTTI (vtable 0x140CE5280). */
class AssetSkylight final : public res::Asset
{
public:
    /** @brief 0x1407F0600 (read). */
    bool Init(const res::ResourcePack& Pack) override;

    /** @brief The picture that a rough surface reflects, or null. */
    const ResTexture* GetDiffuse(void) const noexcept { return m_pDiffuse; }

    /** @brief The sky, blurred more from mip to mip, or null. */
    const ResTexture* GetSpecular(void) const noexcept { return m_pSpecular; }

    /** @brief Fills in what a node takes from the PACK. 0x1407DE4C0 (read). */
    void SetTo(SceneSkyLight& Light) const;

    /** @brief The same for the light of a room, which has only reflections. 0x140842C30 (read). */
    void SetTo(SceneLocalSkyLight& Light) const;

private:
    const tpGxSkyLight* m_pObject = nullptr;
    const ResTexture* m_pDiffuse = nullptr;
    const ResTexture* m_pSpecular = nullptr;
};

} // namespace tp::gx
