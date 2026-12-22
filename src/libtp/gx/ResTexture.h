#pragma once

#include "libtp/gx/TexHead.h"
#include "libtp/res/Resource.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief A .rtex of a loaded PACK, on the GPU. Class name and base from RTTI (vtable 0x140CE2C80). */
class ResTexture final : public res::Resource
{
public:
    /** @brief Finds the header and hands the texture to GxCentral. 0x1407DC300 (read). */
    void Init(void) override;

    /** @brief 0x1407DC4F0 (read). */
    void Release(void) override;

    /**
     * @brief The texture and its view, still without pixels. 0x1407DC580 (read). Retail may leave out the largest mips to stay
     * inside a budget (0x1407D0400); ours has no budget.
     */
    bool CreateTexture(rhi::Device& Device);

    /**
     * @brief Fills an "upload_texture" from the data part and records its copy. 0x1407DC820 (read).
     * @return the upload texture, which must live until the copy has been replayed; null when there is nothing to copy.
     */
    rhi::RefPtr<rhi::Texture> CopyToGpu(rhi::Device& Device, rhi::CommandList& Commands);

    /** @brief The header, or null for a damaged file. Known after Init. */
    const tpGxTexHead* GetTexHead(void) const noexcept { return m_pHead; }
    const rhi::RefPtr<rhi::Texture>& GetTexture(void) const noexcept { return m_Texture; }
    const rhi::RefPtr<rhi::TextureView>& GetTextureView(void) const noexcept { return m_View; }

private:
    const tpGxTexHead* m_pHead = nullptr;
    rhi::RefPtr<rhi::Texture> m_Texture;
    rhi::RefPtr<rhi::TextureView> m_View;
};

} // namespace tp::gx
