#include "libtp/gi/LightmapUvMap.h"

#include "capgras/ByteRange.h"

namespace tp::gi
{

const LightmapUvMap* LightmapUvMap::Open(std::span<const uint8_t> File) noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (!Bytes.Contains(File.data(), sizeof(LightmapUvMap)))
    {
        return nullptr;
    }

    const auto* Map = reinterpret_cast<const LightmapUvMap*>(File.data());

    if (Map->m_Magic != kMagic || Map->m_Version != kVersion)
    {
        return nullptr;
    }

    if (!Bytes.ContainsArray(Map->GetInstances().data(), Map->m_InstanceCount) ||
        !Bytes.ContainsArray(Map->GetShapes().data(), Map->m_ShapeCount) ||
        !Bytes.ContainsArray(Map->GetUvs().data(), Map->m_VertexCount) || !Bytes.ContainsText(Map->GetName()))
    {
        return nullptr;
    }

    const std::span<const uint32_t> Shapes = Map->GetShapes();
    uint32_t Index = 0;

    for (const Instance& Mesh : Map->GetInstances())
    {
        const bool bShares = Mesh.m_SharedWith != kOwnUvs;

        if (bShares && (Mesh.m_SharedWith < 0 || static_cast<uint32_t>(Mesh.m_SharedWith) >= Index))
        {
            return nullptr;
        }

        if (!bShares && (uint64_t{ Mesh.m_FirstShape } + Mesh.m_ShapeCount > Shapes.size() ||
                         uint64_t{ Mesh.m_FirstVertex } + Mesh.m_VertexCount > Map->m_VertexCount))
        {
            return nullptr;
        }

        uint64_t Vertices = 0;

        for (uint32_t Shape = 0; !bShares && Shape < Mesh.m_ShapeCount; ++Shape)
        {
            Vertices += Shapes[Mesh.m_FirstShape + Shape];
        }

        if (!bShares && Vertices != Mesh.m_VertexCount)
        {
            return nullptr;
        }

        ++Index;
    }

    return Map;
}

} // namespace tp::gi
