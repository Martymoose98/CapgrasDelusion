#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

#include "libtp/rhi/Device.h"

namespace tp::gx
{

class ResTexture;

/**
 * @brief Where resources meet the graphics device: they are created on the thread "ResSetup", and what they still need from the
 * GPU is recorded by the next frame. Class name from RTTI, a singleton there too (0x14003E4B0, read).
 */
class GxCentral
{
public:
    static GxCentral& GetInstance(void);

    void Initialize(rhi::Device& Device) noexcept { m_pDevice = &Device; }
    void Finalize(void);

    /** @brief Creates the texture and notes that its pixels are to be copied. 0x1407D0AC0 (read). */
    bool CreateResTexture(ResTexture& Texture);

    /** @brief The texture goes away; forget it if it is still noted. Ours: retail's note holds a handle to the pack instead. */
    void Forget(ResTexture& Texture);

    /** @brief Records the noted copies. Call it once a frame. Retail keeps them in a list of its own, InitCommands (RTTI). */
    void RecordInitCommands(rhi::CommandList& Commands);

private:
    static constexpr size_t kFramesInFlight = 2; // one is recorded while the other is replayed

    rhi::Device* m_pDevice = nullptr;
    std::mutex m_Lock;
    std::vector<ResTexture*> m_Pending;
    std::array<std::vector<rhi::RefPtr<rhi::Texture>>, kFramesInFlight> m_Uploads; // kept until their copies have been replayed
    size_t m_Frame = 0;
};

} // namespace tp::gx
