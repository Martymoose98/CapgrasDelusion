#include "libtp/gi/ResEnlightenLightmapUV.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"

namespace tp::gi
{

void ResEnlightenLightmapUV::Init(void)
{
    m_pMap = LightmapUvMap::Open(GetHeader());

    if (m_pMap == nullptr)
    {
        capgras::Log("%s is a damaged map of a lightmap", GetName());
    }
}

/** @brief The number of a mesh in a level, with the hash of the lighting PACK's name above it (measured, all 43 levels). */
static Geo::GeoGuid MakeMeshGuid(const res::ResourcePack& Lighting, uint32_t MeshId) noexcept
{
    static constexpr uint32_t kBitsPerWord = 32;

    return { uint64_t{ Lighting.GetName().GetHash() } << kBitsPerWord | MeshId, 0 };
}

bool FindMeshLightmap(const res::ResourcePack& Lighting, uint32_t MeshId, gx::MeshLightmap& Result)
{
    const Geo::GeoGuid Wanted = MakeMeshGuid(Lighting, MeshId);

    for (const std::unique_ptr<res::Resource>& File : Lighting.GetResources())
    {
        const auto* Owner = dynamic_cast<const ResEnlightenLightmapUV*>(File.get());
        const LightmapUvMap* Map = Owner != nullptr ? Owner->GetMap() : nullptr;

        if (Map == nullptr)
        {
            continue;
        }

        const std::span<const LightmapUvMap::Instance> Meshes = Map->GetInstances();
        const auto Found = std::find_if(Meshes.begin(), Meshes.end(), [&Wanted](const auto& Mesh) { return Mesh.m_Id.Get() == Wanted; });

        if (Found == Meshes.end())
        {
            continue;
        }

        const LightmapUvMap::Instance& Shape =
            Found->m_SharedWith != LightmapUvMap::kOwnUvs ? Meshes[static_cast<size_t>(Found->m_SharedWith)] : *Found;

        if (Shape.m_VertexCount == 0)
        {
            return false; // it only gives light back
        }

        Result.m_Id = Wanted;
        std::copy(std::begin(Found->m_UvTransform), std::end(Found->m_UvTransform), Result.m_UvTransform.begin());
        Result.m_ShapeSizes = Map->GetShapes().subspan(Shape.m_FirstShape, Shape.m_ShapeCount);
        Result.m_pUvs = reinterpret_cast<const uint8_t*>(Map->GetUvs().data() + Shape.m_FirstVertex);

        return true;
    }

    return false;
}

} // namespace tp::gi
