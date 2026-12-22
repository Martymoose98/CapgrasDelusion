#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "enlighten/GeoGuid.h"
#include "enlighten/GeoInputStream.h"
#include "enlighten/RadDataBlock.h"

namespace Enlighten
{

/** @brief How a system's lightmap is solved. The name and those of the blocks are retail's (its error texts). */
struct RadSystemCore
{
    Geo::GeoGuid m_SystemId;
    int32_t m_OutputWidth;
    int32_t m_OutputHeight;
    int32_t m_Unknown18;             // above 0, or the system is not solved (0x14077F770, read)
    int32_t m_RequiredWorkspaceSize; // of the solver; 0x14077F770 (read)
    int32_t m_PixelCount;            // that are used
    int32_t m_Unknown24;             // 16 in all files
    uint8_t m_bHasDirectionalData;   // 1 in all files; 0x140762B40 (read)
    uint8_t m_Unknown29[7];
    RadDataBlock m_RadiosityPrecomp;
    RadDataBlock m_Unknown40; // empty in all files: a second list for the bounce, 0x14077F3B0 (inferred)
    RadDataBlock m_ResamplingData;
    RadDataBlock m_Unknown60; // empty in all files
};

static_assert(offsetof(RadSystemCore, m_RadiosityPrecomp) == 0x30);
static_assert(sizeof(RadSystemCore) == 0x70);

/** @brief The surface of a system that takes in light. The name and those of the first two blocks are retail's (its error texts). */
struct InputWorkspace
{
    Geo::GeoGuid m_SystemId;
    RadDataBlock m_InputWorkspacePrecomp;
    RadDataBlock m_ProjectedPointData;
    RadDataBlock m_Unknown30;
    RadDataBlock m_ClusterProbeSampleBounceData; // where to look for probes for each cluster
};

static_assert(sizeof(InputWorkspace) == 0x50);

/** @brief Which material lies where on a system. The names are retail's (its error texts). */
struct ClusterAlbedoWorkspaceMaterialData
{
    Geo::GeoGuid m_SystemId;
    RadDataBlock m_ClusterMaterials;
    RadDataBlock m_MaterialGuids;
};

static_assert(sizeof(ClusterAlbedoWorkspaceMaterialData) == 0x30);

/**
 * @brief A loaded .system_sse. Class name from RTTI (vtable 0x140CD1FF0, base IPrecomputeLoaderSystem). Retail can also write the file
 * (0x140795540, slot 3); the game never does, so that is not built.
 *
 * A system is a part of the level that light is worked out for together. All have a surface that takes in light; those with a
 * RadSystemCore also have a lightmap, the others are lit by the probes.
 */
class SystemDataBlock
{
public:
    /** @brief The numbers in front of the data. Retail compares each (0x140794E20, read). */
    struct Versions
    {
        uint32_t m_File = 2;
        uint32_t m_RadSystemCore = 37;
        uint32_t m_InputWorkspace = 17;
        uint32_t m_VisibilityData = 5;
        uint32_t m_AlbedoWorkspaceMaterialData = 12;
    };

    /** @brief The parts a caller can leave out. The values are retail's; the game asks for all (0x14071B7F0, read). */
    enum Parts : uint32_t
    {
        Part_Normals = 1,
        Part_UvTransforms = 2,
        Part_Dependencies = 4,

        Part_All = 0xFFFFFFFF,
    };

    /**
     * @brief Where a mesh's UVs go in the lightmap: u' = m[0] u + m[1] v + m[4], v' = m[2] u + m[3] v + m[5]. The order is inferred; with
     * it every UV of the game lands inside its lightmap (measured, 1,208 meshes).
     */
    struct UvTransform
    {
        float m_Values[6];
    };

    /** @brief A direction for every pixel of a lightmap, four bytes each. */
    struct NormalTexture
    {
        uint32_t m_Width = 0;
        uint32_t m_Height = 0;
        std::span<const uint8_t> m_Pixels;
    };

    SystemDataBlock(void) = default;
    SystemDataBlock(SystemDataBlock&&) = default;
    SystemDataBlock& operator=(SystemDataBlock&&) = default;

    /**
     * @brief Reads the file and points the headers at their blocks. 0x140794E20 and 0x1407949F0 with 0x1407951A0, 0x140795910 and
     * 0x140794220 (read).
     * @return null, or what is wrong.
     */
    const char* Load(Geo::IGeoInputStream& Stream, uint32_t Wanted = Part_All);

    /** @brief Holds every block against its layout, and the parts against each other. Ours. @return null, or what is wrong. */
    const char* FindFault(void) const noexcept;

    const Geo::GeoGuid& GetId(void) const noexcept { return m_Id; }

    /** @brief How many sizes of lightmap there are: 1 in all files. */
    int32_t GetLevelCount(void) const noexcept { return m_LevelCount; }

    /** @brief 0 without a lightmap. 0x1407949D0 and 0x140794860 (read). */
    uint32_t GetWidth(int32_t Level) const noexcept { return GetSize(Level, 0); }
    uint32_t GetHeight(int32_t Level) const noexcept { return GetSize(Level, 1); }

    /** @brief Null for a system without a lightmap. 0x140794890 (read). */
    const RadSystemCore* GetRadSystemCore(int32_t Level) const noexcept;

    const InputWorkspace* GetInputWorkspace(void) const noexcept { return m_pInputWorkspace; }
    const VisibilityHeader* GetVisibilityData(void) const noexcept { return m_pVisibilityData; } // 0x140794880 (read)
    const ClusterAlbedoWorkspaceMaterialData* GetMaterialData(void) const noexcept { return m_pMaterialData; }

    /** @brief 0x140794910, 0x140794950 and 0x1407948D0 (read), in one. */
    NormalTexture GetNormalTexture(int32_t Level) const noexcept;

    /** @brief One for each mesh of the system's .uvlmap, which has the same values (measured, all 154). 0x1407949B0 (read). */
    std::span<const UvTransform> GetUvTransforms(int32_t Level) const noexcept;

    /** @brief The systems whose light reaches this one, nearly always with itself and the sky (measured). 0x1407949A0 (read). */
    std::span<const Geo::GeoGuid> GetDependencies(void) const noexcept;

private:
    static const char* ReadBlock(Geo::IGeoInputStream& Stream, Geo::AlignedBytes& Target);
    static const char* SkipBlock(Geo::IGeoInputStream& Stream);
    static const char* ReadSizes(Geo::IGeoInputStream& Stream, std::vector<int32_t>& Target);

    const char* Initialise(void);
    uint32_t GetSize(int32_t Level, uint32_t Axis) const noexcept;

    Geo::GeoGuid m_Id;
    int32_t m_LevelCount = 0;
    int32_t m_SizeTableLength = 0; // the bytes in front of the first core: two u32 for each level, filled up to 16
    std::vector<int32_t> m_CoreSizes;
    int32_t m_InputWorkspaceSize = 0;
    int32_t m_VisibilitySize = 0;
    int32_t m_MaterialSize = 0;
    std::vector<int32_t> m_NormalSizes;
    int32_t m_UvTransformCount = 0;
    int32_t m_DependencyCount = 0;

    Geo::AlignedBytes m_Radiosity;
    Geo::AlignedBytes m_Normals;
    Geo::AlignedBytes m_UvTransforms;
    Geo::AlignedBytes m_Dependencies;

    std::vector<const RadSystemCore*> m_Cores;
    const InputWorkspace* m_pInputWorkspace = nullptr;
    const VisibilityHeader* m_pVisibilityData = nullptr;
    const ClusterAlbedoWorkspaceMaterialData* m_pMaterialData = nullptr;
};

static_assert(sizeof(SystemDataBlock::UvTransform) == 24);

} // namespace Enlighten
