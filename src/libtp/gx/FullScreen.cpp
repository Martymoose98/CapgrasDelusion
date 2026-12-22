#include "libtp/gx/FullScreen.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/gx/ResShader.h"

namespace tp::gx
{

/** @brief The input of pfx_vv: a corner on the screen and its place in the picture. */
struct ScreenVertex
{
    float m_Position[2];
    float m_TexCoord[2];
};

static constexpr ScreenVertex kTriangle[] = {
    { { -1.0f, 1.0f }, { 0.0f, 0.0f } },
    { { 3.0f, 1.0f }, { 2.0f, 0.0f } },
    { { -1.0f, -3.0f }, { 0.0f, 2.0f } },
};

static constexpr D3D11_INPUT_ELEMENT_DESC kInputElements[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
};

rhi::RefPtr<rhi::Shader> FindShader(ShaderPacks Packs, const char* FileName)
{
    for (const res::ResourcePack* Pack : Packs)
    {
        if (auto* File = dynamic_cast<ResShader*>(Pack->Find(fnd::HashTextPtr(FileName))))
        {
            return File->GetShader();
        }
    }

    capgras::Log("no shader %s", FileName);

    return {};
}

void SetViewport(rhi::CommandList& Commands, float X, float Y, float Width, float Height)
{
    const D3D11_VIEWPORT Viewport = { X, Y, Width, Height, 0.0f, 1.0f };
    Commands.SetViewports({ &Viewport, 1 });
}

// ---- FullScreen ----------------------------------------------------------------------------------------------------

bool FullScreen::Initialize(rhi::Device& Device)
{
    static constexpr uint32_t kWrap = 0;
    static constexpr uint32_t kClamp = 2;

    const auto MakeSampler = [&Device](bool IsLinear, uint32_t Address)
    {
        rhi::SamplerDesc Desc;
        Desc.m_bMinLinear = Desc.m_bMagLinear = Desc.m_bMipLinear = IsLinear ? 1u : 0u;
        Desc.m_AddressU = Desc.m_AddressV = Desc.m_AddressW = Address;

        return Device.CreateSampler(Desc);
    };

    m_Samplers = { MakeSampler(true, kWrap), MakeSampler(false, kWrap), MakeSampler(true, kClamp), MakeSampler(false, kClamp) };

    const rhi::RefPtr<rhi::Buffer> Vertices = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(kTriangle), 1, kTriangle });
    m_Triangle = Vertices ? Device.CreateVertexBufferView(*Vertices, 0, sizeof(ScreenVertex)) : rhi::RefPtr<rhi::VertexBufferView>();

    return m_Triangle && std::all_of(m_Samplers.begin(), m_Samplers.end(), [](const auto& Sampler) { return static_cast<bool>(Sampler); });
}

void FullScreen::Draw(rhi::CommandList& Commands) const
{
    Commands.SetVertexBuffer(*m_Triangle);
    Commands.Draw(static_cast<uint32_t>(std::size(kTriangle)));
}

// ---- FullScreenProgram ---------------------------------------------------------------------------------------------

bool FullScreenProgram::Initialize(rhi::Device& Device, ShaderPacks Packs, const char* PixelShaderName, rhi::BlendMode Blend)
{
    rhi::PipelineDesc Desc;
    Desc.m_VertexShader = FindShader(Packs, "pfx_vv.shbin");
    Desc.m_PixelShader = FindShader(Packs, PixelShaderName);
    Desc.m_InputElements = kInputElements;
    Desc.m_Blend = Blend;
    m_State = Desc.m_VertexShader && Desc.m_PixelShader ? Device.CreatePipelineState(Desc) : rhi::RefPtr<rhi::PipelineState>();

    if (!m_State)
    {
        return false;
    }

    m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*m_State));

    return true;
}

rhi::RefPtr<rhi::DescriptorSet> FullScreenProgram::CreateSet(void) const
{
    return rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(m_Layout));
}

void FullScreenProgram::Draw(rhi::CommandList& Commands, const FullScreen& Screen, const rhi::DescriptorSet& Set) const
{
    Commands.SetPipelineState(*m_State);
    Commands.SetDescriptorSet(Set);
    Screen.Draw(Commands);
    Commands.ResetDescriptorSet(Set);
}

// ---- PictureTarget -------------------------------------------------------------------------------------------------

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
