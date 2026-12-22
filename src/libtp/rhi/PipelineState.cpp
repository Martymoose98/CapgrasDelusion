#include "libtp/rhi/PipelineState.h"

#include <algorithm>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

static bool Check(HRESULT Result, const char* What)
{
    if (FAILED(Result))
    {
        capgras::Log("Direct3D refused %s: 0x%08lX", What, Result);
    }

    return SUCCEEDED(Result);
}

/** @brief The UI's modes with retail's factors (read); that its factor 6 is the target's colour is inferred. */
D3D11_RENDER_TARGET_BLEND_DESC GetBlendDesc(BlendMode Mode) noexcept
{
    D3D11_RENDER_TARGET_BLEND_DESC Blend = {};
    Blend.BlendEnable = Mode != BlendMode::Opaque;
    Blend.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    Blend.DestBlend = D3D11_BLEND_ONE;
    Blend.BlendOp = D3D11_BLEND_OP_ADD;
    Blend.SrcBlendAlpha = D3D11_BLEND_ONE;
    Blend.DestBlendAlpha = D3D11_BLEND_ZERO;
    Blend.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    Blend.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    switch (Mode)
    {
    case BlendMode::Opaque:
        Blend.SrcBlend = D3D11_BLEND_ONE;
        Blend.DestBlend = D3D11_BLEND_ZERO;
        break;
    case BlendMode::Alpha: // 0x1400642D0
        Blend.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        break;
    case BlendMode::Multiply: // 0x140064300
        Blend.SrcBlend = D3D11_BLEND_DEST_COLOR;
        Blend.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        Blend.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        break;
    case BlendMode::Add: // 0x140064340
        break;
    case BlendMode::Subtract: // 0x140064370
        Blend.BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
        break;
    }

    return Blend;
}

bool PipelineState::Initialize(Device& Owner, const PipelineDesc& Desc)
{
    if (!Desc.m_VertexShader)
    {
        return false;
    }

    m_VertexShader = Desc.m_VertexShader;
    m_PixelShader = Desc.m_PixelShader;
    m_GeometryShader = Desc.m_GeometryShader;
    m_DomainShader = Desc.m_DomainShader;
    m_HullShader = Desc.m_HullShader;
    m_Topology = Desc.m_Topology;

    D3D11_BLEND_DESC Blend = {};
    Blend.AlphaToCoverageEnable = Desc.m_bAlphaToCoverage;
    Blend.IndependentBlendEnable = Desc.m_BlendTargetCount > 1;
    std::fill(std::begin(Blend.RenderTarget), std::end(Blend.RenderTarget), GetBlendDesc(Desc.m_Blend));
    std::copy_n(Desc.m_BlendTargets, Desc.m_BlendTargetCount, Blend.RenderTarget);

    D3D11_DEPTH_STENCIL_DESC DepthStencil = {};
    DepthStencil.DepthEnable = Desc.m_bDepthTest || Desc.m_bDepthWrite;
    DepthStencil.DepthWriteMask = Desc.m_bDepthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    DepthStencil.DepthFunc = Desc.m_bDepthTest ? Desc.m_DepthFunction : D3D11_COMPARISON_ALWAYS;
    DepthStencil.StencilEnable = Desc.m_bStencil;
    DepthStencil.StencilReadMask = Desc.m_StencilReadMask;
    DepthStencil.StencilWriteMask = Desc.m_StencilWriteMask;
    DepthStencil.FrontFace = Desc.m_FrontStencil;
    DepthStencil.BackFace = Desc.m_BackStencil;

    D3D11_RASTERIZER_DESC Rasterizer = {};
    Rasterizer.FillMode = Desc.m_FillMode;
    Rasterizer.CullMode = Desc.m_CullMode;
    Rasterizer.FrontCounterClockwise = Desc.m_bFrontCounterClockwise;
    Rasterizer.DepthBias = Desc.m_DepthBias;
    Rasterizer.DepthBiasClamp = Desc.m_DepthBiasClamp;
    Rasterizer.SlopeScaledDepthBias = Desc.m_SlopeScaledDepthBias;
    Rasterizer.DepthClipEnable = Desc.m_bDepthClip;
    Rasterizer.ScissorEnable = Desc.m_bScissor;

    ID3D11Device& Direct3D = Owner.GetDirect3D();

    if (!Desc.m_InputElements.empty())
    {
        const std::span<const uint8_t> Bytecode = m_VertexShader->GetBytecode();
        const HRESULT Result = Direct3D.CreateInputLayout(Desc.m_InputElements.data(), static_cast<UINT>(Desc.m_InputElements.size()),
                                                          Bytecode.data(), Bytecode.size(), &m_InputLayout);

        if (!Check(Result, "an input layout"))
        {
            return false;
        }
    }

    return Check(Direct3D.CreateBlendState(&Blend, &m_BlendState), "a blend state") &&
           Check(Direct3D.CreateDepthStencilState(&DepthStencil, &m_DepthStencilState), "a depth state") &&
           Check(Direct3D.CreateRasterizerState(&Rasterizer, &m_RasterizerState), "a rasterizer state");
}

bool PipelineState::Initialize(Device&, RefPtr<Shader> ComputeShader)
{
    m_ComputeShader = std::move(ComputeShader);

    return m_ComputeShader && m_ComputeShader->GetStage() == StageMask_Compute;
}

const Shader* PipelineState::GetShader(StageMask Stage) const noexcept
{
    switch (Stage)
    {
    case StageMask_Vertex:
        return m_VertexShader.Get();
    case StageMask_Pixel:
        return m_PixelShader.Get();
    case StageMask_Geometry:
        return m_GeometryShader.Get();
    case StageMask_Domain:
        return m_DomainShader.Get();
    case StageMask_Hull:
        return m_HullShader.Get();
    case StageMask_Compute:
        return m_ComputeShader.Get();
    }

    return nullptr;
}

} // namespace tp::rhi
