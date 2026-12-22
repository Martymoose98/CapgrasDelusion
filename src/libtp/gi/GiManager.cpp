#include "libtp/gi/GiManager.h"

#include <chrono>
#include <cstring>
#include <span>
#include <utility>

#include "capgras/Log.h"
#include "libtp/gi/EnlightenAssets.h"
#include "libtp/gi/ResEnlightenAlbedo.h"
#include "libtp/gi/ResEnlightenLightmapUV.h"
#include "libtp/gi/ResEnlightenProbe.h"
#include "libtp/gi/ResEnlightenSystem.h"
#include "libtp/res/ResXonAssetParam.h"

namespace tp::gi
{

// libtp's numbers for the two formats, from the tables that 0x1407222E0 and 0x140722850 look them up in (read).
static constexpr auto kIrradianceFormat = static_cast<rhi::Format>(13); // R16G16B16A16_FLOAT, also for the probes' light
static constexpr auto kDirectionFormat = static_cast<rhi::Format>(28);  // R8G8B8A8_UNORM, also for the probes' indirection

GiManager& GiManager::GetInstance(void)
{
    static GiManager s_Instance;

    return s_Instance;
}

bool GiManager::Initialize(rhi::Device& Device)
{
    m_pDevice = &Device;

    return CreateProbeTextures() && m_Runtime.Initialize();
}

void GiManager::Finalize(void)
{
    m_Runtime.Finalize();
    m_Lightmaps.clear();
    m_LightmapOfMesh.clear();
    m_bHasProbes = false;
    m_LightProbes = {};
    m_ProbeIndirection = {};
    m_ProbeAtlas = {};
    m_ProbeConstantViews = {};
    m_ProbeConstants.Reset();
    m_pDevice = nullptr;
}

// ---- the textures --------------------------------------------------------------------------------------------------

/** @brief 0x1407222E0 and, for a volume, 0x140722850 (read). */
bool GiManager::EnlTexture::Initialize(rhi::Device& Device, const char* Name, rhi::TextureDesc Desc)
{
    m_Texture = Device.CreateTexture(Name, Desc);
    m_View = m_Texture ? Device.CreateTextureView(*m_Texture) : rhi::RefPtr<rhi::TextureView>();

    Desc.m_Flags = rhi::TextureFlag_CopySource_maybe;
    Desc.m_Usage = rhi::TextureUsage::Upload;
    bool bIsWhole = static_cast<bool>(m_View);

    for (rhi::RefPtr<rhi::Texture>& Copy : m_Copies)
    {
        Copy = Device.CreateTexture(Name, Desc);
        bIsWhole = bIsWhole && Copy;
    }

    return bIsWhole;
}

void GiManager::EnlTexture::Write(size_t Copy, const void* Pixels, size_t PixelSize, const Enlighten::GridBox& Box)
{
    rhi::Texture& Target = *m_Copies[Copy];
    const rhi::SubresourceLayout& Layout = Target.GetSubresourceLayout(0);
    const size_t SourceRowSize = Target.GetDesc().m_Width * PixelSize;
    const size_t RowSize = static_cast<size_t>(Box.m_Max.m_X - Box.m_Min.m_X) * PixelSize;
    const size_t Left = static_cast<size_t>(Box.m_Min.m_X) * PixelSize;
    const auto* Source = static_cast<const uint8_t*>(Pixels);
    uint8_t* Memory = Target.Map() + Layout.m_Offset;

    for (auto Slice = static_cast<size_t>(Box.m_Min.m_Z); Slice < static_cast<size_t>(Box.m_Max.m_Z); ++Slice)
    {
        for (auto Row = static_cast<size_t>(Box.m_Min.m_Y); Row < static_cast<size_t>(Box.m_Max.m_Y); ++Row)
        {
            const uint8_t* From = Source + (Slice * Layout.m_RowCount + Row) * SourceRowSize;
            memcpy(Memory + Slice * Layout.m_SlicePitch + Row * Layout.m_RowPitch + Left, From + Left, RowSize);
        }
    }

    Target.Unmap();
}

/** @brief 0x140719FB0 (read). */
bool GiManager::CreateProbeTextures(void)
{
    static constexpr const char* kAtlasNames[] = { "enl_pppi_ShAtlas_R", "enl_pppi_ShAtlas_G", "enl_pppi_ShAtlas_B" };
    static constexpr auto kWindowSize = static_cast<uint32_t>(Enlighten::PppiManager::kWindowSize);

    rhi::TextureDesc Desc;
    Desc.m_Type = rhi::TextureType::Texture3D;
    Desc.m_Width = kWindowSize;
    Desc.m_Height = kWindowSize;
    Desc.m_DepthOrArraySize = kWindowSize * static_cast<uint32_t>(Enlighten::PppiManager::kWindowCount);
    Desc.m_Format = kDirectionFormat;
    bool bIsWhole = m_ProbeIndirection.m_Volume.Initialize(*m_pDevice, "enl_pppi_Indirection", Desc);
    m_LightProbes.m_Indirection = m_ProbeIndirection.m_Volume.m_View;

    Desc.m_Width = Desc.m_Height = Desc.m_DepthOrArraySize = static_cast<uint32_t>(Enlighten::PppiManager::kAtlasSize);
    Desc.m_Format = kIrradianceFormat;

    for (size_t Colour = 0; Colour < m_ProbeAtlas.size(); ++Colour)
    {
        bIsWhole = bIsWhole && m_ProbeAtlas[Colour].m_Volume.Initialize(*m_pDevice, kAtlasNames[Colour], Desc);
        m_LightProbes.m_Coefficients[Colour] = m_ProbeAtlas[Colour].m_Volume.m_View;
    }

    m_ProbeConstants = m_pDevice->CreateBuffer({ rhi::BufferFlag_Constant, sizeof(rs::SystemCbLightProbe), kCopyCount });

    for (uint32_t Version = 0; m_ProbeConstants && Version < kCopyCount; ++Version)
    {
        m_ProbeConstantViews[Version] = m_pDevice->CreateConstantBufferView(*m_ProbeConstants, Version);
    }

    return bIsWhole && m_ProbeConstants;
}

void GiManager::ProbeTexture::Record(rhi::CommandList& Commands, const void* Texels, size_t TexelSize,
                                     std::span<const Enlighten::GridBox> Changes)
{
    const rhi::TextureDesc& Desc = m_Volume.m_Texture->GetDesc();
    const Enlighten::GridBox Whole = { {},
                                       { static_cast<int32_t>(Desc.m_Width), static_cast<int32_t>(Desc.m_Height),
                                         static_cast<int32_t>(Desc.m_DepthOrArraySize) } };
    bool bIsWritten = false;

    for (const Enlighten::GridBox& Change : std::exchange(m_bIsNew, false) ? std::span(&Whole, 1) : Changes)
    {
        if (Change.IsEmpty())
        {
            continue;
        }

        const rhi::TexelOffset Place = { static_cast<uint32_t>(Change.m_Min.m_X), static_cast<uint32_t>(Change.m_Min.m_Y),
                                         static_cast<uint32_t>(Change.m_Min.m_Z) };
        const rhi::TexelExtent Size = { static_cast<uint32_t>(Change.m_Max.m_X) - Place.m_X,
                                        static_cast<uint32_t>(Change.m_Max.m_Y) - Place.m_Y,
                                        static_cast<uint32_t>(Change.m_Max.m_Z) - Place.m_Z };

        m_Volume.Write(m_NextCopy, Texels, TexelSize, Change);
        Commands.CopyTextureRegion(*m_Volume.m_Texture, 0, Place, *m_Volume.m_Copies[m_NextCopy], 0, Place, Size);
        bIsWritten = true;
    }

    if (bIsWritten)
    {
        m_NextCopy = (m_NextCopy + 1) % kCopyCount;
    }
}

/** @brief The end of 0x14071CD10 (read). */
void GiManager::RecordProbes(rhi::CommandList& Commands)
{
    const auto Record = [this, &Commands](const Enlighten::PppiManager& Probes, const rs::SystemCbLightProbe& Constants)
    {
        // The probes of a level that has gone leave changes, too, and those are told only once.
        m_ProbeIndirection.Record(Commands, Probes.GetIndirection().data(), sizeof(Enlighten::PppiManager::BlockReference),
                                  Probes.GetChangedWindows());

        for (size_t Colour = 0; Colour < m_ProbeAtlas.size(); ++Colour)
        {
            m_ProbeAtlas[Colour].Record(Commands, Probes.GetAtlas(Colour).data(), sizeof(Enlighten::HalfColour),
                                        std::span(&Probes.GetChangedAtlas(), 1));
        }

        m_bHasProbes = Probes.GetProbeSetCount() != 0;

        if (!m_bHasProbes)
        {
            return;
        }

        if (!m_LightProbes.m_Constants || memcmp(&m_LastProbeConstants, &Constants, sizeof(Constants)) != 0)
        {
            memcpy(m_ProbeConstants->GetMemory(static_cast<uint32_t>(m_NextProbeConstants)), &Constants, sizeof(Constants));
            m_LastProbeConstants = Constants;
            m_LightProbes.m_Constants = m_ProbeConstantViews[m_NextProbeConstants];
            m_NextProbeConstants = (m_NextProbeConstants + 1) % kCopyCount;
        }
    };

    m_Runtime.ReadProbes(Record);
}

/**
 * DELIBERATE DEVIATION: in retail the solver's thread writes into the copies itself, which stay mapped. Here the thread that draws does
 * it, since a texture of ours can only be mapped by one thread at a time; the picture is the same.
 */
void GiManager::RecordTextures(rhi::CommandList& Commands)
{
    for (size_t Index = 0; Index < m_Lightmaps.size(); ++Index)
    {
        LightmapTextures& Textures = m_Lightmaps[Index];

        const auto Upload = [&Textures, &Commands](const Enlighten::SolvedLightmap& Solved)
        {
            const size_t Copy = Textures.m_NextCopy;
            const rhi::TextureDesc& Desc = Textures.m_Irradiance.m_Texture->GetDesc();
            const Enlighten::GridBox Whole = { {}, { static_cast<int32_t>(Desc.m_Width), static_cast<int32_t>(Desc.m_Height), 1 } };
            Textures.m_Irradiance.Write(Copy, Solved.m_Irradiance.data(), sizeof(Solved.m_Irradiance[0]), Whole);
            Textures.m_Direction.Write(Copy, Solved.m_Directions.data(), sizeof(Solved.m_Directions[0]), Whole);
            Commands.CopyTextureRegion(*Textures.m_Irradiance.m_Texture, 0, *Textures.m_Irradiance.m_Copies[Copy], 0);
            Commands.CopyTextureRegion(*Textures.m_Direction.m_Texture, 0, *Textures.m_Direction.m_Copies[Copy], 0);
            Textures.m_NextCopy = (Copy + 1) % kCopyCount;
        };

        Textures.m_Version = m_Runtime.ReadLightmap(Index, Textures.m_Version, Upload);
    }

    RecordProbes(Commands);
}

bool GiManager::Find(const Geo::GeoGuid& Mesh, rhi::RefPtr<rhi::TextureView>& Irradiance,
                     rhi::RefPtr<rhi::TextureView>& Direction) const
{
    const auto Found = m_LightmapOfMesh.find(Mesh);

    if (Found == m_LightmapOfMesh.end() || m_Lightmaps[Found->second].m_Version == 0)
    {
        return false;
    }

    Irradiance = m_Lightmaps[Found->second].m_Irradiance.m_View;
    Direction = m_Lightmaps[Found->second].m_Direction.m_View;

    return true;
}

// ---- a level's data ------------------------------------------------------------------------------------------------

/** @brief The object in a PACK's .xap that says what is in it. */
template <typename Asset>
static const Asset* FindAsset(const res::ResourcePack& Pack)
{
    for (const std::unique_ptr<res::Resource>& File : Pack.GetResources())
    {
        const auto* Param = dynamic_cast<const res::ResXonAssetParam*>(File.get());
        const Asset* Object = Param != nullptr ? Param->FindObject<Asset>() : nullptr;

        if (Object != nullptr)
        {
            return Object;
        }
    }

    return nullptr;
}

void GiManager::AddAlbedo(const res::ResourcePack& Lighting)
{
    const auto* Baked = FindAsset<tpGiEnlightenAsset>(Lighting);

    for (const res::ResourcePack::Depend& Needed : Lighting.GetDepends())
    {
        const auto* Colours = Needed.m_Pack ? FindAsset<tpGiEnlightenAlbedoAsset>(*Needed.m_Pack) : nullptr;

        if (Baked == nullptr || Colours == nullptr || Colours->m_BakeKey != Baked->m_BakeKey)
        {
            continue;
        }

        for (const std::unique_ptr<res::Resource>& File : Needed.m_Pack->GetResources())
        {
            const auto* Owner = dynamic_cast<const ResEnlightenAlbedo*>(File.get());

            if (Owner != nullptr && Owner->GetMap() != nullptr && !m_Runtime.AddAlbedo(*Owner->GetMap()))
            {
                capgras::Log("%s belongs to no system", Owner->GetName());
            }
        }
    }
}

bool GiManager::AddAsset(const res::ResourcePack& Lighting)
{
    if (m_pDevice == nullptr)
    {
        return false;
    }

    const auto Begin = std::chrono::steady_clock::now();
    size_t SystemCount = 0;
    size_t ProbeSetCount = 0;

    for (const std::unique_ptr<res::Resource>& File : Lighting.GetResources())
    {
        if (const auto* System = dynamic_cast<const ResEnlightenSystem*>(File.get()); System != nullptr)
        {
            SystemCount += m_Runtime.AddSystem(System->GetHeader(), System->GetName()) ? 1 : 0;
        }

        if (const auto* Probes = dynamic_cast<const ResEnlightenProbe*>(File.get()); Probes != nullptr)
        {
            ProbeSetCount += m_Runtime.AddProbeSet(Probes->GetHeader(), Probes->GetName()) ? 1 : 0;
        }
    }

    AddAlbedo(Lighting);

    for (size_t Index = m_Lightmaps.size(); Index < m_Runtime.GetLightmapCount(); ++Index)
    {
        rhi::TextureDesc Desc;
        Desc.m_Width = static_cast<uint32_t>(m_Runtime.GetLightmapWidth(Index));
        Desc.m_Height = static_cast<uint32_t>(m_Runtime.GetLightmapHeight(Index));
        Desc.m_Format = kIrradianceFormat;
        rhi::TextureDesc DirectionDesc = Desc;
        DirectionDesc.m_Format = kDirectionFormat;
        LightmapTextures& Textures = m_Lightmaps.emplace_back();

        if (!Textures.m_Irradiance.Initialize(*m_pDevice, "enl_irradiance", Desc) ||
            !Textures.m_Direction.Initialize(*m_pDevice, "enl_direction", DirectionDesc))
        {
            capgras::Log("a lightmap of %u x %u cannot be created", Desc.m_Width, Desc.m_Height);
            RemoveAsset();
            return false;
        }
    }

    // Which mesh lies in which of them.
    for (const std::unique_ptr<res::Resource>& File : Lighting.GetResources())
    {
        const auto* Owner = dynamic_cast<const ResEnlightenLightmapUV*>(File.get());
        const LightmapUvMap* Map = Owner != nullptr ? Owner->GetMap() : nullptr;

        for (size_t Index = 0; Map != nullptr && Index < m_Runtime.GetLightmapCount(); ++Index)
        {
            if (m_Runtime.GetLightmapSystem(Index) != Map->m_SystemId.Get())
            {
                continue;
            }

            for (const LightmapUvMap::Instance& Mesh : Map->GetInstances())
            {
                m_LightmapOfMesh[Mesh.m_Id.Get()] = Index;
            }
        }
    }

    const std::chrono::duration<double, std::milli> Passed = std::chrono::steady_clock::now() - Begin;
    capgras::Log("%s: %zu systems, %zu lightmaps for %zu meshes, %zu sets of probes, taken in within %.0f ms", Lighting.GetName().GetText(),
                 SystemCount, m_Lightmaps.size(), m_LightmapOfMesh.size(), ProbeSetCount, Passed.count());

    return SystemCount != 0;
}

void GiManager::RemoveAsset(void)
{
    m_Runtime.RemoveAll();
    m_Lightmaps.clear();
    m_LightmapOfMesh.clear();
    m_bHasProbes = false;
}

} // namespace tp::gi
