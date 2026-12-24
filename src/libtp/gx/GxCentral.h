#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

#include "libtp/gx/MaterialPipeline.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

class ResMesh;
class ResTexture;

/**
 * @brief Where resources meet the graphics device: they are created on the thread "ResSetup", and what they still need from the
 * GPU is recorded by the next frame. Class name from RTTI, a singleton there too (0x14003E4B0, read).
 */
class GxCentral
{
public:
    static GxCentral& GetInstance(void);

    /** @brief Makes the samplers too. 0x1407D1120 (read). */
    void Initialize(rhi::Device& Device);
    void Finalize(void);

    /** @brief Creates the texture and notes that its pixels are to be copied. 0x1407D0AC0 (read). */
    bool CreateResTexture(ResTexture& Texture);

    /**
     * @brief Creates the buffers with their contents, so nothing is left to copy. 0x1407D08C0 (read); retail then notes a
     * ResMeshCopyFunc for the next frame, whose work is not read.
     */
    bool CreateResMesh(ResMesh& Mesh);

    /** @brief The texture goes away; forget it if it is still noted. Ours: retail's note holds a handle to the pack instead. */
    void Forget(ResTexture& Texture);

    /** @brief The sampler for the textures of a pass that have none of their own. 0x1407D0360 and 0x1407D0380 (read). */
    const rhi::RefPtr<rhi::Sampler>& GetSampler(MaterialPipelineInitializerBase::PassSampler Wanted) const noexcept;

    /**
     * @brief The player's setting for the filtering of textures: 16, 8, 4 or 2. While nothing is recorded in this frame yet. 0x1407D10C0
     * (read) puts another sampler there; ours changes the one that all materials have already.
     */
    void SetAnisotropy(uint32_t Value);

    /**
     * @brief Records the copies that were noted and are not recorded yet. Every task calls it that draws; the first one of a frame gets them.
     * Retail keeps them in a list of its own, InitCommands (RTTI).
     */
    void RecordInitCommands(rhi::CommandList& Commands);

    /** @brief Lets go of what the last replay has copied. Once a frame, when that replay is over and this frame's has not begun. Ours. */
    void ReadyToNextFrame(void);

    /** @brief How many textures wait for a replay to copy them. For tests. */
    size_t GetUploadCount(void) const noexcept;

private:
    static constexpr size_t kFramesInFlight = 2; // one is recorded while the other is replayed
    static constexpr uint32_t kBestAnisotropy = 16; // the first of the five settings; the others are 8, 4, 2 and 2 (0x1403B3E30, read)

    rhi::Device* m_pDevice = nullptr;
    std::mutex m_Lock;
    std::vector<ResTexture*> m_Pending;
    std::array<std::vector<rhi::RefPtr<rhi::Texture>>, kFramesInFlight> m_Uploads; // kept until their copies have been replayed
    size_t m_Frame = 0;

    using PassSampler = MaterialPipelineInitializerBase::PassSampler;
    std::array<rhi::RefPtr<rhi::Sampler>, static_cast<size_t>(PassSampler::Count)> m_Samplers; // +0x1D8 to +0x210
    rhi::RefPtr<rhi::Sampler> m_TextureSampler; // +0x218: the player's setting for the filtering of textures
    uint32_t m_Anisotropy = kBestAnisotropy;
};

} // namespace tp::gx
