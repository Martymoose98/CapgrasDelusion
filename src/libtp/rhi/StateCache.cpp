#include "libtp/rhi/StateCache.h"

#include <algorithm>
#include <functional>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

static constexpr UINT kAllSamples = 0xFFFFFFFF;

void StateCache::Initialize(Device& Owner)
{
    m_pContext = &Owner.GetImmediateContext();
    m_pAnnotation = Owner.GetAnnotation();
}

void StateCache::Reset(void)
{
    m_pContext->ClearState();
    m_pState = nullptr;
    m_pNextState = nullptr;
    m_Vertex = StageResources();
    m_Pixel = StageResources();
    std::fill(std::begin(m_Targets), std::end(m_Targets), nullptr);
    m_TargetCount = 0;
    m_pDepth = nullptr;
    m_bTargetsDirty = false;
}

void StateCache::SetRenderTargets(std::span<ID3D11RenderTargetView* const> Targets, ID3D11DepthStencilView* Depth)
{
    m_pDepth = Depth;
    std::copy(Targets.begin(), Targets.end(), m_Targets);
    m_TargetCount = static_cast<uint32_t>(Targets.size());

    // A target may still be bound as a compute output or as another target: unbind both, and bind the new ones with the next draw.
    ID3D11UnorderedAccessView* NoViews[D3D11_PS_CS_UAV_REGISTER_COUNT] = {};
    ID3D11RenderTargetView* NoTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    m_pContext->CSSetUnorderedAccessViews(0, D3D11_PS_CS_UAV_REGISTER_COUNT, NoViews, nullptr);
    m_pContext->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, NoTargets, nullptr);

    m_bTargetsDirty = true;
}

void StateCache::SetShaderResource(ID3D11ShaderResourceView* View, uint32_t Register, uint32_t Stages) noexcept
{
    if (Register >= kShaderResourceCount)
    {
        return;
    }

    if ((Stages & StageMask_Vertex) != 0)
    {
        m_Vertex.m_Wanted[Register] = View;
    }

    if ((Stages & StageMask_Pixel) != 0)
    {
        m_Pixel.m_Wanted[Register] = View;
    }

    if ((Stages & ~(StageMask_Vertex | StageMask_Pixel)) != 0)
    {
        capgras::NotBuilt(0x1407A7440, "shader resources of the geometry, domain, hull and compute stages");
    }
}

void StateCache::SetConstantBuffer(Buffer& Source, uint32_t Version, uint32_t Register, uint32_t Stages)
{
    ID3D11Buffer* Constants = Source.GetBuffer();
    Source.FlushVersion(*m_pContext, Version);

    if ((Stages & StageMask_Vertex) != 0)
    {
        m_pContext->VSSetConstantBuffers(Register, 1, &Constants);
    }

    if ((Stages & StageMask_Pixel) != 0)
    {
        m_pContext->PSSetConstantBuffers(Register, 1, &Constants);
    }
}

void StateCache::SetSampler(ID3D11SamplerState* State, uint32_t Register, uint32_t Stages)
{
    if ((Stages & StageMask_Pixel) != 0)
    {
        m_pContext->PSSetSamplers(Register, 1, &State);
    }

    if ((Stages & StageMask_Compute) != 0)
    {
        m_pContext->CSSetSamplers(Register, 1, &State);
    }
}

void StateCache::FlushForDraw(void)
{
    FlushPipelineState();
    FlushStage(m_Vertex, &ID3D11DeviceContext::VSSetShaderResources);
    FlushStage(m_Pixel, &ID3D11DeviceContext::PSSetShaderResources);

    if (m_bTargetsDirty)
    {
        m_pContext->OMSetRenderTargets(m_TargetCount, m_Targets, m_pDepth);
        m_bTargetsDirty = false;
    }
}

/** @brief 0x1407A7730 (read). Retail compares the parts of the two states one by one; ours sets all of a new one. */
void StateCache::FlushPipelineState(void)
{
    if (m_pNextState == nullptr || m_pNextState == m_pState)
    {
        return;
    }

    static constexpr FLOAT kBlendFactor[4] = {};
    const PipelineState& State = *m_pNextState;

    m_pContext->OMSetBlendState(State.GetBlendState(), kBlendFactor, kAllSamples);
    m_pContext->OMSetDepthStencilState(State.GetDepthStencilState(), 0);
    m_pContext->RSSetState(State.GetRasterizerState());
    m_pContext->VSSetShader(State.GetVertexShader().GetVertexShader(), nullptr, 0);
    m_pContext->PSSetShader(State.GetPixelShader().GetPixelShader(), nullptr, 0);
    m_pContext->IASetInputLayout(State.GetInputLayout());
    m_pContext->IASetPrimitiveTopology(State.GetTopology());

    m_pState = m_pNextState;
}

/** @brief One call per register that changed, as 0x1407A8260 does (read). */
void StateCache::FlushStage(StageResources& Stage, SetShaderResources Function)
{
    for (uint32_t Register = 0; Register < kShaderResourceCount; ++Register)
    {
        if (Stage.m_Bound[Register] != Stage.m_Wanted[Register])
        {
            std::invoke(Function, m_pContext, Register, 1, &Stage.m_Wanted[Register]);
            Stage.m_Bound[Register] = Stage.m_Wanted[Register];
        }
    }
}

} // namespace tp::rhi
