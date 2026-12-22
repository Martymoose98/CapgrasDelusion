#include "libtp/gx/PictureTarget.h"

#include <algorithm>

namespace tp::gx
{

void SetViewport(rhi::CommandList& Commands, float X, float Y, float Width, float Height)
{
    const D3D11_VIEWPORT Viewport = { X, Y, Width, Height, 0.0f, 1.0f };
    Commands.SetViewports({ &Viewport, 1 });
}

bool PictureTarget::Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height)
{
    rhi::TextureDesc Desc;
    Desc.m_Flags = rhi::TextureFlag_RenderTarget | rhi::TextureFlag_ShaderResource;
    Desc.m_Width = std::max(Width, 1u);
    Desc.m_Height = std::max(Height, 1u);
    Desc.m_Format = Format;

    const rhi::RefPtr<rhi::Texture> Texture = Device.CreateTexture(Name, Desc);
    const rhi::RefPtr<rhi::RenderTargetView> Target =
        Texture ? Device.CreateRenderTargetView(*Texture) : rhi::RefPtr<rhi::RenderTargetView>();

    if (!Target)
    {
        return false;
    }

    m_View = Device.CreateTextureView(*Texture);
    m_Lump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &Target, 1 }));
    m_Width = Desc.m_Width;
    m_Height = Desc.m_Height;

    return static_cast<bool>(m_View);
}

void PictureTarget::Begin(rhi::CommandList& Commands) const
{
    Commands.BeginRenderPass(*m_Lump);
    SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(m_Width), static_cast<float>(m_Height));
}

} // namespace tp::gx
