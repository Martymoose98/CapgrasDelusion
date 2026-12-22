#pragma once

#include <memory>

#include "libtp/gi/LightmapUvMap.h"
#include "libtp/gx/MeshLightmap.h"
#include "libtp/res/Resource.h"
#include "libtp/res/ResourcePack.h"

namespace tp::gi
{

/** @brief A .uvlmap of a loaded PACK. Class name from RTTI (vtable 0x140CC2DC0). */
class ResEnlightenLightmapUV final : public res::Resource
{
public:
    /** @brief 0x14071ABB0 (read), which also makes a vertex buffer for every shape; ours leaves that to the mesh. */
    void Init(void) override;
    void Release(void) override { m_pMap = nullptr; }

    /** @brief Null for a damaged file. */
    const LightmapUvMap* GetMap(void) const noexcept { return m_pMap; }

private:
    const LightmapUvMap* m_pMap = nullptr;
};

/**
 * @brief The place of a mesh of a level in one of its lightmaps.
 * @param Lighting the level's PACK "<level>_gi", whose name is a part of every GUID in it.
 * @param MeshId the number of the mesh's record in the level.
 * @return false for a mesh that has none.
 */
bool FindMeshLightmap(const res::ResourcePack& Lighting, uint32_t MeshId, gx::MeshLightmap& Result);

} // namespace tp::gi
