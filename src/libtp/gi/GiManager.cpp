#include "libtp/gi/GiManager.h"

#include <chrono>
#include <cstring>
#include <span>

#include "capgras/Log.h"
#include "libtp/gi/EnlightenAssets.h"
#include "libtp/gi/ResEnlightenAlbedo.h"
#include "libtp/gi/ResEnlightenLightmapUV.h"
#include "libtp/gi/ResEnlightenSystem.h"
#include "libtp/res/ResXonAssetParam.h"

namespace tp::gi
{

// libtp's numbers for the two formats, from the table that 0x1407222E0 looks them up in (read).
static constexpr auto kIrradianceFormat = static_cast<rhi::Format>(13); // R16G16B16A16_FLOAT
static constexpr auto kDirectionFormat = static_cast<rhi::Format>(28);  // R8G8B8A8_UNORM

GiManager& GiManager::GetInstance(void)
{
    static GiManager s_Instance;

    return s_Instance;
}

bool GiManager::Initialize(rhi::Device& Device)
{
    m_pDevice = &Device;

    return m_Runtime.Initialize();
}

void GiManager::Finalize(void)
{
    m_Runtime.Finalize();
    m_Lightmaps.clear();
    m_LightmapOfMesh.clear();
    m_pDevice = nullptr;
}

// ---- the textures --------------------------------------------------------------------------------------------------

/** @brief 0x1407222E0 (read). */
bool GiManager::EnlTexture::Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height)
{
    rhi::TextureDesc Desc;
    Desc.m_Width = Width;
    Desc.m_Height = Height;
    Desc.m_Format = Format;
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

void GiManager::EnlTexture::Write(size_t Copy, const void* Pixels, size_t RowSize)
{
    rhi::Texture& Target = *m_Copies[Copy];
    const rhi::SubresourceLayout& Layout = Target.GetSubresourceLayout(0);
    const auto* Source = static_cast<const uint8_t*>(Pixels);
    uint8_t* Memory = Target.Map();

    for (uint32_t Row = 0; Row < Layout.m_RowCount; ++Row)
    {
        memcpy(Memory + Layout.m_Offset + Row * Layout.m_RowPitch, Source + Row * RowSize, RowSize);
    }

    Target.Unmap();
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
            const size_t Width = static_cast<size_t>(Solved.m_Width);
            Textures.m_Irradiance.Write(Copy, Solved.m_Irradiance.data(), Width * sizeof(Solved.m_Irradiance[0]));
            Textures.m_Direction.Write(Copy, Solved.m_Directions.data(), Width * sizeof(Solved.m_Directions[0]));
            Commands.CopyTextureRegion(*Textures.m_Irradiance.m_Texture, 0, *Textures.m_Irradiance.m_Copies[Copy], 0);
            Commands.CopyTextureRegion(*Textures.m_Direction.m_Texture, 0, *Textures.m_Direction.m_Copies[Copy], 0);
            Textures.m_NextCopy = (Copy + 1) % kCopyCount;
        };

        Textures.m_Version = m_Runtime.ReadLightmap(Index, Textures.m_Version, Upload);
    }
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

    for (const std::unique_ptr<res::Resource>& File : Lighting.GetResources())
    {
        if (const auto* System = dynamic_cast<const ResEnlightenSystem*>(File.get()); System != nullptr)
        {
            SystemCount += m_Runtime.AddSystem(System->GetHeader(), System->GetName()) ? 1 : 0;
        }
    }

    AddAlbedo(Lighting);

    for (size_t Index = m_Lightmaps.size(); Index < m_Runtime.GetLightmapCount(); ++Index)
    {
        const auto Width = static_cast<uint32_t>(m_Runtime.GetLightmapWidth(Index));
        const auto Height = static_cast<uint32_t>(m_Runtime.GetLightmapHeight(Index));
        LightmapTextures& Textures = m_Lightmaps.emplace_back();

        if (!Textures.m_Irradiance.Initialize(*m_pDevice, "enl_irradiance", kIrradianceFormat, Width, Height) ||
            !Textures.m_Direction.Initialize(*m_pDevice, "enl_direction", kDirectionFormat, Width, Height))
        {
            capgras::Log("a lightmap of %u x %u cannot be created", Width, Height);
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
    capgras::Log("%s: %zu systems, %zu lightmaps for %zu meshes, taken in within %.0f ms", Lighting.GetName().GetText(), SystemCount,
                 m_Lightmaps.size(), m_LightmapOfMesh.size(), Passed.count());

    return SystemCount != 0;
}

void GiManager::RemoveAsset(void)
{
    m_Runtime.RemoveAll();
    m_Lightmaps.clear();
    m_LightmapOfMesh.clear();
}

} // namespace tp::gi
