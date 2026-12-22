#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "libtp/rhi/Resources.h"

namespace tp::eft
{
class ResEfd;
}

namespace tp::gx
{
class ResTexture;
}

namespace tp::res
{
class ResourcePack;
}

namespace tp::effect_lib
{

/** @brief The textures of the loaded files by their numbers. Ours: retail asks its wrapper for each (0x140836570, read). */
class EffectTextures
{
public:
    /** @brief @param Pack the PACK that File is in; it has the textures too, and has to be ready. */
    void Add(const eft::ResEfd& File, const res::ResourcePack& Pack);

    void Remove(const eft::ResEfd& File) { m_Files.erase(&File); }

    /** @brief Null for a texture that is not there, or not made yet. */
    rhi::RefPtr<rhi::TextureView> Find(const eft::ResEfd* pFile, int32_t Texture) const;

private:
    std::unordered_map<const eft::ResEfd*, std::vector<const gx::ResTexture*>> m_Files;
};

} // namespace tp::effect_lib
