#include "libtp/rs/ScreenPass.h"

#include <cstddef>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/gx/ResShader.h"

namespace tp::rs
{

struct ScreenVertex
{
    float m_Position[2];
    float m_Uv[2];
};

static constexpr ScreenVertex kTriangle[] = { { { -1.0f, 1.0f }, { 0.0f, 0.0f } },
                                              { { 3.0f, 1.0f }, { 2.0f, 0.0f } },
                                              { { -1.0f, -3.0f }, { 0.0f, 2.0f } } };

/** @brief 0x14152BD50 (read). */
static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_Uv), D3D11_INPUT_PER_VERTEX_DATA, 0 },
};

bool ScreenTriangle::Initialize(rhi::Device& Device)
{
    const rhi::RefPtr<rhi::Buffer> Vertices = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(kTriangle), 1, kTriangle });

    if (!Vertices)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Vertices, 0, sizeof(ScreenVertex));

    return static_cast<bool>(m_Vertices);
}

std::span<const D3D11_INPUT_ELEMENT_DESC> ScreenTriangle::GetFarPlaneElements(void) noexcept
{
    static constexpr D3D11_INPUT_ELEMENT_DESC kFarElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    return kFarElements;
}

bool ScreenTriangle::InitializeAtFarPlane(rhi::Device& Device)
{
    static constexpr float kFarTriangle[][4] = { { -1.0f, 1.0f, 1.0f, 1.0f }, { 3.0f, 1.0f, 1.0f, 1.0f }, { -1.0f, -3.0f, 1.0f, 1.0f } };
    static_assert(std::size(kFarTriangle) == std::size(kTriangle));

    const rhi::RefPtr<rhi::Buffer> Vertices = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(kFarTriangle), 1, kFarTriangle });

    if (!Vertices)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Vertices, 0, sizeof(kFarTriangle[0]));

    return static_cast<bool>(m_Vertices);
}

void ScreenTriangle::Draw(rhi::CommandList& Commands) const
{
    Commands.SetVertexBuffer(*m_Vertices);
    Commands.Draw(static_cast<uint32_t>(std::size(kTriangle)));
}

rhi::RefPtr<rhi::Shader> FindShader(const res::ResourcePack& Shaders, const char* FileName)
{
    auto* File = dynamic_cast<gx::ResShader*>(Shaders.Find(fnd::HashTextPtr(FileName)));

    if (File == nullptr)
    {
        capgras::Log("%s: no shader %s", Shaders.GetName().GetText(), FileName);
        return {};
    }

    return File->GetShader();
}

bool ScreenProgram::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const char* FileName, rhi::PipelineDesc State)
{
    if (!State.m_VertexShader)
    {
        State.m_VertexShader = FindShader(Shaders, "rs_quad_vv.shbin");
    }

    State.m_PixelShader = FindShader(Shaders, FileName);
    State.m_InputElements = State.m_InputElements.empty() ? std::span<const D3D11_INPUT_ELEMENT_DESC>(kElements) : State.m_InputElements;
    m_State = State.m_VertexShader && State.m_PixelShader ? Device.CreatePipelineState(State) : rhi::RefPtr<rhi::PipelineState>();

    if (!m_State)
    {
        return false;
    }

    m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*m_State));

    return true;
}

rhi::RefPtr<rhi::DescriptorSet> ScreenProgram::CreateSet(void) const
{
    return rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(m_Layout));
}

void ScreenProgram::Draw(rhi::CommandList& Commands, const rhi::DescriptorSet& Set, const ScreenTriangle& Triangle) const
{
    Commands.SetPipelineState(*m_State);
    Commands.SetDescriptorSet(Set);
    Triangle.Draw(Commands);
    Commands.ResetDescriptorSet(Set);
}

} // namespace tp::rs
