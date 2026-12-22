#pragma once

#include <cstdint>
#include <span>

#include "libtp/gx/TexHead.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/**
 * @brief A .rtex on the GPU. Class name from RTTI, where it is also a tp::res::Resource; that comes with the resource manager. The
 * header and the data must outlive CopyToGpu.
 */
class ResTexture
{
public:
    ResTexture(void) = default;

    ResTexture(const ResTexture&) = delete;
    ResTexture& operator=(const ResTexture&) = delete;

    /**
     * @brief The texture and its view, still without pixels. 0x1407DC580 (read). Retail may leave out the largest mips to stay
     * inside a budget (0x1407D0400); ours has no budget.
     */
    bool CreateTexture(rhi::Device& Device, const char* Name, const tpGxTexHead& Head, std::span<const uint8_t> Data);

    /** @brief Fills an "upload_texture" from the data part and records its copy. 0x1407DC820 (read). */
    bool CopyToGpu(rhi::Device& Device, rhi::CommandList& Commands);

    const rhi::RefPtr<rhi::Texture>& GetTexture(void) const noexcept { return m_Texture; }
    const rhi::RefPtr<rhi::TextureView>& GetTextureView(void) const noexcept { return m_View; }

private:
    const tpGxTexHead* m_pHead = nullptr;
    std::span<const uint8_t> m_Data;
    rhi::RefPtr<rhi::Texture> m_Texture;
    rhi::RefPtr<rhi::TextureView> m_View;
    rhi::RefPtr<rhi::Texture> m_Upload; // kept until the copy has been replayed; retail leaves that to its garbage collector
    bool m_bHasPixels = false;
};

} // namespace tp::gx
