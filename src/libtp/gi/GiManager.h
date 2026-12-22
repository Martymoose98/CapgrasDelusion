#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include "libtp/gi/RuntimeManager.h"
#include "libtp/gx/MeshLightmap.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"
#include "libtp/rhi/Resources.h"

namespace tp::gi
{

/**
 * @brief The light that the surfaces of a level throw on each other: takes the level's data, tells the solver what shines, and has the
 * textures with what comes out. Class name from RTTI. The lightmaps are built; the probes, which light everything without a lightmap, are
 * not yet.
 *
 * A frame: SetSettings, then the lights between BeginLights and EndLights of GetRuntime, if it takes them; RecordTextures on the frame's
 * list, before anything is drawn with the textures; and Find for each mesh.
 */
class GiManager final : public gx::ILightmapSource
{
public:
    static GiManager& GetInstance(void); // 0x140080AE0 with 0x140712120 (read)

    /** @brief Starts the solver's thread. 0x1407124C0 (read in part). */
    bool Initialize(rhi::Device& Device);

    /** @brief Lets go of all, when nothing recorded is in use any more. */
    void Finalize(void);

    /**
     * @brief Takes the systems of a level's "<level>_gi", and the colours of their surfaces from the "_gi_albedo" that it needs, if both
     * were made together. 0x1407131E0 (read). It reads all of it at once and may take a while.
     */
    bool AddAsset(const res::ResourcePack& Lighting);

    /** @brief 0x1407138E0 (read in part); here there is one level at a time. */
    void RemoveAsset(void);

    RuntimeManager& GetRuntime(void) noexcept { return m_Runtime; }

    /** @brief Brings what the solver has finished since the last time into the textures. 0x14071CD10 with 0x140723630 (read). */
    void RecordTextures(rhi::CommandList& Commands);

    /** @brief 0x140712C90 with 0x140719DA0 and 0x140719CA0 (read). */
    bool Find(const Geo::GeoGuid& Mesh, rhi::RefPtr<rhi::TextureView>& Irradiance,
              rhi::RefPtr<rhi::TextureView>& Direction) const override;

private:
    static constexpr size_t kCopyCount = 3; // in 0x1407222E0 (read): one is written while the others may still be read

    /** @brief A texture and the memory it is filled from, in turns. tp::gi::EnlTexture (RTTI). */
    struct EnlTexture
    {
        rhi::RefPtr<rhi::Texture> m_Texture;
        rhi::RefPtr<rhi::TextureView> m_View;
        std::array<rhi::RefPtr<rhi::Texture>, kCopyCount> m_Copies;

        bool Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height);
        void Write(size_t Copy, const void* Pixels, size_t RowSize);
    };

    struct LightmapTextures
    {
        EnlTexture m_Irradiance;
        EnlTexture m_Direction;
        uint32_t m_Version = 0; // of the lightmap that is in them; 0: none
        size_t m_NextCopy = 0;
    };

    void AddAlbedo(const res::ResourcePack& Lighting);

    rhi::Device* m_pDevice = nullptr;
    RuntimeManager m_Runtime;
    std::vector<LightmapTextures> m_Lightmaps;         // as RuntimeManager has them
    std::map<Geo::GeoGuid, size_t> m_LightmapOfMesh; // for each mesh of a system with a lightmap
};

} // namespace tp::gi
