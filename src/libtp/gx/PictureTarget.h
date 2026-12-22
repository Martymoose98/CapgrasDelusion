#pragma once

#include <cstdint>

#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief R16G16B16A16_FLOAT: what light is kept in on its way to the screen; PfxSystem +0x20 and target 2 of the frame (read). */
static constexpr auto kPictureFormat = static_cast<rhi::Format>(13);

/** @brief A picture that one pass draws and the next one reads. Either side may be missing, for one that comes from or goes elsewhere. */
struct PictureTarget
{
    rhi::RefPtr<rhi::TextureView> m_View;
    rhi::RefPtr<rhi::DrawLump> m_Lump;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    rhi::RefPtr<rhi::Texture> m_Texture; // for copies; missing in one that comes from elsewhere

    bool Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height);

    /** @brief Opens a render pass over all of it. 0x1408F0EE0 (read), which sets the same rectangle for the scissors. */
    void Begin(rhi::CommandList& Commands) const;
};

/** @brief A viewport with the full range of depths. */
void SetViewport(rhi::CommandList& Commands, float X, float Y, float Width, float Height);

} // namespace tp::gx
