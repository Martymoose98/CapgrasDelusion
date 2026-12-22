#include "enlighten/SystemDataBlock.h"

#include <algorithm>
#include <cstring>

#include "enlighten/RadProbeSetCore.h"

namespace Enlighten
{

static constexpr uint32_t kBlockHoldsBytes = 1; // the only kind of block in the files (measured); retail refuses 0
static constexpr const char* kTooShort = "a system's file ends too early";

/** @brief The bytes from the position on, without moving it; how retail would fail on a damaged size is not ours to repeat. */
static bool HasLeft(Geo::IGeoInputStream& Stream, uint64_t Size)
{
    const uint64_t Start = Stream.GetPosition();

    return Stream.SetPosition(Start + Size) && Stream.SetPosition(Start);
}

const char* SystemDataBlock::ReadBlock(Geo::IGeoInputStream& Stream, Geo::AlignedBytes& Target)
{
    const auto Type = Stream.ReadValue<uint32_t>();
    const auto Size = Stream.ReadValue<uint32_t>();

    if (Type != kBlockHoldsBytes || Size == 0)
    {
        return "a system has a block of the wrong kind or without a size";
    }

    if (!HasLeft(Stream, Size))
    {
        return kTooShort;
    }

    Target = Geo::AlignedBytes(Size);
    Stream.Read(Target.data(), Size, 1);

    return Stream.IsOk() ? nullptr : kTooShort;
}

const char* SystemDataBlock::SkipBlock(Geo::IGeoInputStream& Stream)
{
    Stream.ReadValue<uint32_t>();
    const auto Size = Stream.ReadValue<uint32_t>();

    return Stream.SetPosition(Stream.GetPosition() + Size) ? nullptr : kTooShort;
}

const char* SystemDataBlock::ReadSizes(Geo::IGeoInputStream& Stream, std::vector<int32_t>& Target)
{
    const auto Count = Stream.ReadValue<int32_t>();

    if (Count < 0 || !HasLeft(Stream, static_cast<uint64_t>(Count) * sizeof(int32_t)))
    {
        return kTooShort;
    }

    Target.resize(static_cast<size_t>(Count));
    Stream.Read(Target.data(), sizeof(int32_t), Target.size());

    return std::ranges::all_of(Target, [](int32_t Size) { return Size >= 0; }) ? nullptr : "a system has a part of a negative size";
}

const char* SystemDataBlock::Load(Geo::IGeoInputStream& Stream, uint32_t Wanted)
{
    static constexpr Versions kExpected{};

    *this = SystemDataBlock();

    if (Stream.ReadValue<uint32_t>() != kPrecomputedFileMagic)
    {
        return "a system has the wrong magic number";
    }

    const auto Found = Stream.ReadValue<Versions>();

    if (memcmp(&Found, &kExpected, sizeof(Versions)) != 0)
    {
        return "a system has another version";
    }

    Stream.Read(&m_Id, sizeof(m_Id), 1);
    m_LevelCount = Stream.ReadValue<int32_t>();
    m_SizeTableLength = Stream.ReadValue<int32_t>();

    if (const char* Problem = ReadSizes(Stream, m_CoreSizes))
    {
        return Problem;
    }

    m_InputWorkspaceSize = Stream.ReadValue<int32_t>();
    m_VisibilitySize = Stream.ReadValue<int32_t>();
    m_MaterialSize = Stream.ReadValue<int32_t>();

    if (const char* Problem = ReadSizes(Stream, m_NormalSizes))
    {
        return Problem;
    }

    m_UvTransformCount = Stream.ReadValue<int32_t>();
    m_DependencyCount = Stream.ReadValue<int32_t>();

    struct Part
    {
        bool m_bInFile;
        bool m_bWanted;
        Geo::AlignedBytes& m_Target;
    };

    const Part Blocks[] = {
        { true, true, m_Radiosity },
        { !m_NormalSizes.empty(), (Wanted & Part_Normals) != 0, m_Normals },
        { m_UvTransformCount > 0, (Wanted & Part_UvTransforms) != 0, m_UvTransforms },
        { m_DependencyCount > 0, (Wanted & Part_Dependencies) != 0, m_Dependencies },
    };

    for (const Part& Block : Blocks)
    {
        const char* Problem = nullptr;

        if (Block.m_bInFile)
        {
            Problem = Block.m_bWanted ? ReadBlock(Stream, Block.m_Target) : SkipBlock(Stream);
        }

        if (Problem != nullptr)
        {
            return Problem;
        }
    }

    return Stream.IsOk() ? Initialise() : kTooShort;
}

/**
 * @brief Points the blocks of the header at Header to the bytes behind it, each on a border of 16. 0x1407953A0, 0x1407952F0 and the
 * end of 0x1407949F0 (read).
 * @return whether they end where the part does.
 */
static bool PointBlocksBehind(uint8_t* Header, size_t HeaderSize, std::span<RadDataBlock* const> Blocks, uint64_t PartSize)
{
    uint64_t Position = HeaderSize;

    for (RadDataBlock* Block : Blocks)
    {
        Block->m_Data = nullptr;

        if (Block->m_Length <= 0)
        {
            continue;
        }

        Position = Geo::AlignToDataBlock(Position);

        // Retail compares only the end, after it has set the addresses.
        if (Position + static_cast<uint64_t>(Block->m_Length) > PartSize)
        {
            return false;
        }

        Block->m_Data = Header + Position;
        Position += static_cast<uint64_t>(Block->m_Length);
    }

    return Position == PartSize || Geo::AlignToDataBlock(Position) == PartSize;
}

const char* SystemDataBlock::Initialise(void)
{
    static constexpr const char* kWrongPart = "a part of a system does not end where its blocks do";

    if (m_Id == Geo::kInvalidGuid)
    {
        return "a system has no id";
    }

    if (m_LevelCount < 0 || m_SizeTableLength < 0 || static_cast<uint64_t>(m_LevelCount) * 2 * sizeof(uint32_t) > m_Radiosity.size() ||
        m_InputWorkspaceSize < 0 || m_VisibilitySize < 0 || m_MaterialSize < 0)
    {
        return "a system has an impossible count";
    }

    uint64_t Position = static_cast<uint64_t>(m_SizeTableLength);

    /** @brief The next part of the block, or null when it is not all there. Every part is a multiple of 16 bytes long (measured). */
    const auto Take = [&](int32_t Size, size_t HeaderSize) -> uint8_t*
    {
        const uint64_t Start = Position;
        Position += static_cast<uint64_t>(Size);
        const bool bWhole =
            static_cast<size_t>(Size) >= HeaderSize && Position <= m_Radiosity.size() && Start % Geo::kDataBlockAlignment == 0;

        return bWhole ? m_Radiosity.data() + Start : nullptr;
    };

    for (const int32_t Size : m_CoreSizes)
    {
        if (Size <= 0)
        {
            continue;
        }

        auto* Core = reinterpret_cast<RadSystemCore*>(Take(Size, sizeof(RadSystemCore)));

        if (Core == nullptr)
        {
            return kWrongPart;
        }

        RadDataBlock* const Blocks[] = { &Core->m_RadiosityPrecomp, &Core->m_Unknown40, &Core->m_ResamplingData, &Core->m_Unknown60 };

        if (!PointBlocksBehind(reinterpret_cast<uint8_t*>(Core), sizeof(RadSystemCore), Blocks, static_cast<uint64_t>(Size)))
        {
            return kWrongPart;
        }

        m_Cores.push_back(Core);
    }

    if (m_InputWorkspaceSize > 0)
    {
        auto* Input = reinterpret_cast<InputWorkspace*>(Take(m_InputWorkspaceSize, sizeof(InputWorkspace)));

        if (Input == nullptr)
        {
            return kWrongPart;
        }

        RadDataBlock* const Blocks[] = { &Input->m_InputWorkspacePrecomp, &Input->m_ProjectedPointData, &Input->m_Unknown30,
                                         &Input->m_ClusterProbeSampleBounceData };

        if (!PointBlocksBehind(reinterpret_cast<uint8_t*>(Input), sizeof(InputWorkspace), Blocks,
                               static_cast<uint64_t>(m_InputWorkspaceSize)))
        {
            return kWrongPart;
        }

        m_pInputWorkspace = Input;
    }

    if (m_VisibilitySize > 0)
    {
        const uint8_t* Visibility = Take(m_VisibilitySize, sizeof(VisibilityHeader));

        if (Visibility == nullptr || FindVisibilityFault({ Visibility, static_cast<size_t>(m_VisibilitySize) }) != nullptr)
        {
            return "a system's visibility data are damaged";
        }

        m_pVisibilityData = reinterpret_cast<const VisibilityHeader*>(Visibility);
    }

    if (m_MaterialSize > 0)
    {
        auto* Material = reinterpret_cast<ClusterAlbedoWorkspaceMaterialData*>(
            Take(m_MaterialSize, sizeof(ClusterAlbedoWorkspaceMaterialData)));

        if (Material == nullptr)
        {
            return kWrongPart;
        }

        RadDataBlock* const Blocks[] = { &Material->m_ClusterMaterials, &Material->m_MaterialGuids };

        if (!PointBlocksBehind(reinterpret_cast<uint8_t*>(Material), sizeof(ClusterAlbedoWorkspaceMaterialData), Blocks,
                               static_cast<uint64_t>(m_MaterialSize)))
        {
            return kWrongPart;
        }

        m_pMaterialData = Material;
    }

    return Position == m_Radiosity.size() ? nullptr : "a system's data do not end with their last part";
}

uint32_t SystemDataBlock::GetSize(int32_t Level, uint32_t Axis) const noexcept
{
    if (Level < 0 || Level >= m_LevelCount || m_Radiosity.empty())
    {
        return 0;
    }

    return reinterpret_cast<const uint32_t*>(m_Radiosity.data())[2 * static_cast<uint32_t>(Level) + Axis];
}

const RadSystemCore* SystemDataBlock::GetRadSystemCore(int32_t Level) const noexcept
{
    // Retail compares with the count of levels and only then asks whether there is any core at all.
    const bool bExists = Level >= 0 && Level < m_LevelCount && static_cast<size_t>(Level) < m_Cores.size();

    return bExists ? m_Cores[static_cast<size_t>(Level)] : nullptr;
}

SystemDataBlock::NormalTexture SystemDataBlock::GetNormalTexture(int32_t Level) const noexcept
{
    struct Head
    {
        uint32_t m_Width;
        uint32_t m_Height;
    };

    if (Level < 0 || static_cast<size_t>(Level) >= m_NormalSizes.size())
    {
        return {};
    }

    uint64_t Start = 0;

    for (int32_t Before = 0; Before < Level; ++Before)
    {
        Start += static_cast<uint64_t>(m_NormalSizes[static_cast<size_t>(Before)]);
    }

    const uint64_t Size = static_cast<uint64_t>(m_NormalSizes[static_cast<size_t>(Level)]);

    if (Size < sizeof(Head) || Start + Size > m_Normals.size())
    {
        return {};
    }

    const auto* Header = reinterpret_cast<const Head*>(m_Normals.data() + Start);
    const uint64_t PixelBytes = uint64_t{ Header->m_Width } * Header->m_Height * sizeof(uint32_t);

    if (PixelBytes / sizeof(uint32_t) > Size || PixelBytes > Size - sizeof(Head))
    {
        return {};
    }

    return { Header->m_Width, Header->m_Height, { reinterpret_cast<const uint8_t*>(Header + 1), static_cast<size_t>(PixelBytes) } };
}

std::span<const SystemDataBlock::UvTransform> SystemDataBlock::GetUvTransforms(int32_t Level) const noexcept
{
    const uint64_t Count = m_UvTransformCount > 0 ? static_cast<uint64_t>(m_UvTransformCount) : 0;

    if (Level < 0 || Level >= m_LevelCount || (static_cast<uint64_t>(Level) + 1) * Count * sizeof(UvTransform) > m_UvTransforms.size())
    {
        return {};
    }

    const auto* First = reinterpret_cast<const UvTransform*>(m_UvTransforms.data());

    return { First + static_cast<uint64_t>(Level) * Count, static_cast<size_t>(Count) };
}

std::span<const Geo::GeoGuid> SystemDataBlock::GetDependencies(void) const noexcept
{
    return { reinterpret_cast<const Geo::GeoGuid*>(m_Dependencies.data()), m_Dependencies.size() / sizeof(Geo::GeoGuid) };
}

const char* SystemDataBlock::FindFault(void) const noexcept
{
    if (m_pInputWorkspace == nullptr || m_pMaterialData == nullptr || m_pInputWorkspace->m_SystemId != m_Id ||
        m_pMaterialData->m_SystemId != m_Id)
    {
        return "a system lacks a part, or has one of another system";
    }

    const RadDataBlock* const Blocks[] = { &m_pInputWorkspace->m_InputWorkspacePrecomp, &m_pInputWorkspace->m_ProjectedPointData,
                                           &m_pInputWorkspace->m_Unknown30,             &m_pInputWorkspace->m_ClusterProbeSampleBounceData,
                                           &m_pMaterialData->m_ClusterMaterials,        &m_pMaterialData->m_MaterialGuids };

    for (const RadDataBlock* Block : Blocks)
    {
        const char* Fault = Block->m_Data != nullptr ? Enlighten::FindFault(Block->m_Type, Block->GetBytes()) : nullptr;

        if (Fault != nullptr)
        {
            return Fault;
        }
    }

    const int32_t ClusterCount = m_pInputWorkspace->m_InputWorkspacePrecomp.Get<InputWorkspaceHeader>()->m_ClusterCount;

    const char* VisibilityFault = m_pVisibilityData != nullptr ? FindVisibilityFault(*m_pVisibilityData, ClusterCount) : nullptr;

    if (VisibilityFault != nullptr)
    {
        return VisibilityFault;
    }

    for (size_t Level = 0; Level < m_Cores.size(); ++Level)
    {
        const RadSystemCore& Core = *m_Cores[Level];
        const char* Fault = Enlighten::FindFault(Core.m_RadiosityPrecomp.m_Type, Core.m_RadiosityPrecomp.GetBytes());
        Fault = Fault != nullptr ? Fault : Enlighten::FindFault(Core.m_ResamplingData.m_Type, Core.m_ResamplingData.GetBytes());

        if (Fault != nullptr)
        {
            return Fault;
        }

        const int32_t Index = static_cast<int32_t>(Level);
        const auto* Radiosity = Core.m_RadiosityPrecomp.Get<RadiosityHeader>();

        const auto* Resampling = Core.m_ResamplingData.Get<ResamplingHeader>();
        const auto IsOutside = [Radiosity](const ResamplingHeader::SinglePixel& Pixel)
        { return Pixel.m_X >= Radiosity->m_Width || Pixel.m_Y >= Radiosity->m_Height; };

        if (Resampling->m_ClusterCount != ClusterCount || Resampling->m_StartCount != Radiosity->m_GroupCount + 1 ||
            std::ranges::any_of(Resampling->GetSinglePixels(), IsOutside))
        {
            return "the way back from a lightmap to its system does not fit them";
        }

        if (Core.m_SystemId != m_Id || Core.m_OutputWidth != Radiosity->m_Width || Core.m_OutputHeight != Radiosity->m_Height ||
            GetWidth(Index) != Radiosity->m_Width || GetHeight(Index) != Radiosity->m_Height)
        {
            return "a system's lightmap has several sizes";
        }

        if (!m_Normals.empty())
        {
            const NormalTexture Normals = GetNormalTexture(Index);

            if (Normals.m_Width != Radiosity->m_Width || Normals.m_Height != Radiosity->m_Height)
            {
                return "a system's normals have another size than its lightmap";
            }
        }
    }

    if (!m_UvTransforms.empty() &&
        m_UvTransforms.size() != static_cast<uint64_t>(m_UvTransformCount) * static_cast<uint64_t>(m_LevelCount) * sizeof(UvTransform))
    {
        return "a system has another number of UV transforms than it says";
    }

    if (!m_Dependencies.empty() && m_Dependencies.size() != static_cast<uint64_t>(m_DependencyCount) * sizeof(Geo::GeoGuid))
    {
        return "a system has another number of dependencies than it says";
    }

    return nullptr;
}

} // namespace Enlighten
