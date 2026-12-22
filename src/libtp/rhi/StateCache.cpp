#include "libtp/rhi/StateCache.h"

#include <algorithm>

#include "libtp/rhi/BindingAudit.h"
#include "libtp/rhi/Device.h"
#include "libtp/rhi/EventTimer.h"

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
    ID3D11DeviceContext* Context = m_pContext;
    ID3DUserDefinedAnnotation* Annotation = m_pAnnotation;
    EventTimer* Timer = m_pTimer;
    BindingAudit* Audit = m_pAudit;

    Context->ClearState();
    *this = StateCache();
    m_pContext = Context;
    m_pAnnotation = Annotation;
    m_pTimer = Timer;
    m_pAudit = Audit;
}

void StateCache::BeginEvent(const wchar_t* Name)
{
    m_pAnnotation->BeginEvent(Name);

    if (m_pTimer != nullptr)
    {
        m_pTimer->Begin(Name);
    }

    if (m_pAudit != nullptr)
    {
        m_pAudit->BeginEvent(Name);
    }
}

void StateCache::EndEvent(void)
{
    if (m_pTimer != nullptr)
    {
        m_pTimer->End();
    }

    if (m_pAudit != nullptr)
    {
        m_pAudit->EndEvent();
    }

    m_pAnnotation->EndEvent();
}

void StateCache::NoteEmptySlot(uint32_t Slot)
{
    if (m_pAudit != nullptr)
    {
        m_pAudit->NoteEmptySlot(Slot);
    }
}

void StateCache::BeginReadBack(void)
{
    if (m_pTimer != nullptr)
    {
        m_pTimer->BeginPause();
    }
}

void StateCache::EndReadBack(void)
{
    if (m_pTimer != nullptr)
    {
        m_pTimer->EndPause();
    }
}

// ---- What the commands set -----------------------------------------------------------------------------------------

void StateCache::SetRenderTargets(std::span<ID3D11RenderTargetView* const> Targets, ID3D11DepthStencilView* Depth)
{
    m_pDepth = Depth;
    std::copy(Targets.begin(), Targets.end(), m_Targets);
    m_TargetCount = static_cast<uint32_t>(Targets.size());

    // A target may still be bound as a compute output or as another target: unbind both, and bind the new ones with the next draw.
    ID3D11UnorderedAccessView* NoViews[D3D11_PS_CS_UAV_REGISTER_COUNT] = {};
    ID3D11RenderTargetView* NoTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    m_pContext->CSSetUnorderedAccessViews(0, D3D11_PS_CS_UAV_REGISTER_COUNT, NoViews, nullptr);
    m_ComputeOutputs.m_Bound = {};
    m_pContext->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, NoTargets, nullptr);

    for (ID3D11RenderTargetView* Target : Targets)
    {
        StopReading(Target);
    }

    StopReading(Depth);
    m_bTargetsDirty = true;
}

/**
 * Differs from retail on purpose: there Direct3D unbinds such a picture by itself, behind the back of the arrays, and it would be taken for
 * bound when the next shader wants to read it. That retail has no other cure is inferred.
 */
bool StateCache::StopReading(ID3D11View* Target, uint32_t StageCount)
{
    if (Target == nullptr)
    {
        return false;
    }

    const auto IsOf = [](ID3D11View* View, const Microsoft::WRL::ComPtr<ID3D11Resource>& Wanted)
    {
        Microsoft::WRL::ComPtr<ID3D11Resource> Resource;

        if (View != nullptr)
        {
            View->GetResource(&Resource);
        }

        return Resource != nullptr && Resource == Wanted;
    };

    Microsoft::WRL::ComPtr<ID3D11Resource> Written;
    Target->GetResource(&Written);
    bool bWasRead = false;

    for (uint32_t Number = 0; Number < StageCount; ++Number)
    {
        auto& Stage = m_Resources[Number];

        for (uint32_t Register = 0; Register < Stage.m_Wanted.size(); ++Register)
        {
            if (IsOf(Stage.m_Wanted[Register], Written))
            {
                Stage.Set(Register, nullptr);
            }

            // It leaves its register before the target is bound: the stages come first in a draw.
            if (IsOf(Stage.m_Bound[Register], Written))
            {
                Stage.m_bDirty = true;
                bWasRead = true;
            }
        }
    }

    return bWasRead;
}

void StateCache::SetPipelineState(const PipelineState& State)
{
    if (State.IsGraphics())
    {
        m_pNextState = &State;
        return;
    }

    ID3D11ComputeShader* Program = State.GetShader(StageMask_Compute)->GetComputeShader();
    m_pComputeState = &State;

    if (Program != m_pComputeShader)
    {
        m_pContext->CSSetShader(Program, nullptr, 0);
        m_pComputeShader = Program;
    }
}

void StateCache::SetStencilReference(uint8_t Value) noexcept
{
    m_bStencilReferenceDirty = m_bStencilReferenceDirty || Value != m_StencilReference;
    m_StencilReference = Value;
}

template <typename T, size_t Count>
void StateCache::SetStages(std::array<Registers<T, Count>, kStageCount>& Tables, uint32_t Stages, uint32_t Register, T* Object) noexcept
{
    for (uint32_t Stage = 0; Stage < kStageCount; ++Stage)
    {
        if ((Stages & (1u << Stage)) != 0)
        {
            Tables[Stage].Set(Register, Object);
        }
    }
}

void StateCache::SetShaderResource(const ShaderResourceView* View, uint32_t Register, uint32_t Stages)
{
    if (View != nullptr && View->GetBuffer() != nullptr)
    {
        View->GetBuffer()->FlushVersion(*m_pContext, 0);
    }

    SetStages(m_Resources, Stages, Register, View != nullptr ? View->GetView() : nullptr);
}

void StateCache::SetConstantBuffer(Buffer* Source, uint32_t Version, uint32_t Register, uint32_t Stages)
{
    if (Source != nullptr)
    {
        Source->FlushVersion(*m_pContext, Version);

        if (m_pAudit != nullptr)
        {
            m_pAudit->NoteConstants(*Source, Version);
        }
    }

    SetStages(m_Constants, Stages, Register, Source != nullptr ? Source->GetBuffer() : nullptr);
}

void StateCache::SetSampler(ID3D11SamplerState* State, uint32_t Register, uint32_t Stages) noexcept
{
    SetStages(m_Samplers, Stages, Register, State);
}

void StateCache::SetUnorderedAccess(ID3D11UnorderedAccessView* View, uint32_t Register, uint32_t Stages) noexcept
{
    ((Stages & StageMask_Compute) != 0 ? m_ComputeOutputs : m_PixelOutputs).Set(Register, View);
}

// ---- Handing it to Direct3D ----------------------------------------------------------------------------------------

template <typename T, size_t Count>
void StateCache::Flush(Registers<T, Count>& Table, SetFunction<T> Function)
{
    if (!Table.m_bDirty)
    {
        return;
    }

    for (uint32_t Register = 0; Register < Count; ++Register)
    {
        if (Table.m_Bound[Register] != Table.m_Wanted[Register])
        {
            (m_pContext->*Function)(Register, 1, &Table.m_Wanted[Register]);
            Table.m_Bound[Register] = Table.m_Wanted[Register];
        }
    }

    Table.m_bDirty = false;
}

void StateCache::FlushStage(uint32_t Stage)
{
    using Context = ID3D11DeviceContext;

    static constexpr SetFunction<ID3D11Buffer> kSetConstants[kStageCount] = {
        &Context::VSSetConstantBuffers, &Context::PSSetConstantBuffers, &Context::GSSetConstantBuffers,
        &Context::DSSetConstantBuffers, &Context::HSSetConstantBuffers, &Context::CSSetConstantBuffers,
    };
    static constexpr SetFunction<ID3D11ShaderResourceView> kSetResources[kStageCount] = {
        &Context::VSSetShaderResources, &Context::PSSetShaderResources, &Context::GSSetShaderResources,
        &Context::DSSetShaderResources, &Context::HSSetShaderResources, &Context::CSSetShaderResources,
    };
    static constexpr SetFunction<ID3D11SamplerState> kSetSamplers[kStageCount] = {
        &Context::VSSetSamplers, &Context::PSSetSamplers, &Context::GSSetSamplers,
        &Context::DSSetSamplers, &Context::HSSetSamplers, &Context::CSSetSamplers,
    };

    Flush(m_Constants[Stage], kSetConstants[Stage]);
    Flush(m_Resources[Stage], kSetResources[Stage]);
    Flush(m_Samplers[Stage], kSetSamplers[Stage]);
}

void StateCache::FlushForDraw(void)
{
    FlushPipelineState();

    for (uint32_t Stage = 0; Stage < kGraphicsStageCount; ++Stage)
    {
        FlushStage(Stage);
    }

    // What a compute shader has read may be a target now, and has to leave its register first: see StopReading.
    Flush(m_Resources[kComputeStage], &ID3D11DeviceContext::CSSetShaderResources);
    FlushTargets();

    if (m_pAudit != nullptr && m_pState != nullptr)
    {
        m_pAudit->Check(*m_pContext, *m_pState);
    }
}

void StateCache::FlushForDispatch(void)
{
    // The other way round: what a draw has read may be written now.
    for (ID3D11UnorderedAccessView* Output : m_ComputeOutputs.m_Wanted)
    {
        if (m_ComputeOutputs.m_bDirty && StopReading(Output, kGraphicsStageCount))
        {
            for (uint32_t Stage = 0; Stage < kGraphicsStageCount; ++Stage)
            {
                FlushStage(Stage);
            }
        }
    }

    FlushComputeOutputs();
    FlushStage(kComputeStage);

    if (m_pAudit != nullptr && m_pComputeState != nullptr)
    {
        m_pAudit->Check(*m_pContext, *m_pComputeState);
    }
}

/** @brief 0x1407A7730 (read). Retail compares the parts of the two states one by one; ours sets all of a new one. */
void StateCache::FlushPipelineState(void)
{
    static constexpr FLOAT kBlendFactor[4] = {};

    if (m_pNextState == nullptr)
    {
        return;
    }

    const PipelineState& State = *m_pNextState;

    if (m_pNextState == m_pState)
    {
        if (m_bStencilReferenceDirty)
        {
            m_pContext->OMSetDepthStencilState(State.GetDepthStencilState(), m_StencilReference);
            m_bStencilReferenceDirty = false;
        }

        return;
    }

    const Shader* Vertex = State.GetShader(StageMask_Vertex);
    const Shader* Pixel = State.GetShader(StageMask_Pixel);
    const Shader* Geometry = State.GetShader(StageMask_Geometry);
    const Shader* Domain = State.GetShader(StageMask_Domain);
    const Shader* Hull = State.GetShader(StageMask_Hull);

    m_pContext->OMSetBlendState(State.GetBlendState(), kBlendFactor, kAllSamples);
    m_pContext->OMSetDepthStencilState(State.GetDepthStencilState(), m_StencilReference);
    m_pContext->RSSetState(State.GetRasterizerState());
    m_pContext->VSSetShader(Vertex->GetVertexShader(), nullptr, 0);
    m_pContext->PSSetShader(Pixel != nullptr ? Pixel->GetPixelShader() : nullptr, nullptr, 0);
    m_pContext->GSSetShader(Geometry != nullptr ? Geometry->GetGeometryShader() : nullptr, nullptr, 0);
    m_pContext->DSSetShader(Domain != nullptr ? Domain->GetDomainShader() : nullptr, nullptr, 0);
    m_pContext->HSSetShader(Hull != nullptr ? Hull->GetHullShader() : nullptr, nullptr, 0);
    m_pContext->IASetInputLayout(State.GetInputLayout());
    m_pContext->IASetPrimitiveTopology(State.GetTopology());

    m_pState = m_pNextState;
    m_bStencilReferenceDirty = false;
}

/**
 * @brief What a compute shader writes. Before a resource is written it must not be read any more, nor be written at another register.
 *
 * Differs from retail on purpose: retail unbinds such a resource behind the back of its own arrays, and would take it for bound when the
 * next shader wants to read it.
 */
void StateCache::FlushComputeOutputs(void)
{
    if (!m_ComputeOutputs.m_bDirty)
    {
        return;
    }

    ID3D11ShaderResourceView* const NoResource = nullptr;
    ID3D11UnorderedAccessView* const NoOutput = nullptr;
    auto& Read = m_Resources[kComputeStage];

    for (uint32_t Register = 0; Register < m_ComputeOutputs.m_Wanted.size(); ++Register)
    {
        ID3D11UnorderedAccessView* Wanted = m_ComputeOutputs.m_Wanted[Register];

        if (Wanted == m_ComputeOutputs.m_Bound[Register])
        {
            continue;
        }

        if (Wanted != nullptr)
        {
            Microsoft::WRL::ComPtr<ID3D11Resource> Written;
            Wanted->GetResource(&Written);

            for (uint32_t Other = 0; Other < Read.m_Bound.size(); ++Other)
            {
                Microsoft::WRL::ComPtr<ID3D11Resource> Bound;

                if (Read.m_Bound[Other] != nullptr)
                {
                    Read.m_Bound[Other]->GetResource(&Bound);
                }

                if (Bound && Bound == Written)
                {
                    m_pContext->CSSetShaderResources(Other, 1, &NoResource);
                    Read.m_Bound[Other] = nullptr;
                    Read.m_bDirty = true;
                }
            }

            for (uint32_t Other = 0; Other < m_ComputeOutputs.m_Bound.size(); ++Other)
            {
                if (m_ComputeOutputs.m_Bound[Other] == Wanted)
                {
                    m_pContext->CSSetUnorderedAccessViews(Other, 1, &NoOutput, nullptr);
                    m_ComputeOutputs.m_Bound[Other] = nullptr;
                }
            }
        }

        m_pContext->CSSetUnorderedAccessViews(Register, 1, &Wanted, nullptr);
        m_ComputeOutputs.m_Bound[Register] = Wanted;
    }

    m_ComputeOutputs.m_bDirty = false;
}

/** @brief The targets, with what the pixel shader writes besides behind them. 0x1407A7B90 (read). */
void StateCache::FlushTargets(void)
{
    if (!m_bTargetsDirty && !m_PixelOutputs.m_bDirty)
    {
        return;
    }

    const auto IsSet = [](ID3D11UnorderedAccessView* View) { return View != nullptr; };
    const auto& Outputs = m_PixelOutputs.m_Wanted;
    const auto First = std::find_if(Outputs.begin() + std::min<size_t>(m_TargetCount, Outputs.size()), Outputs.end(), IsSet);
    const auto Last = std::find_if(Outputs.rbegin(), std::make_reverse_iterator(First), IsSet).base();

    if (First != Last)
    {
        m_pContext->OMSetRenderTargetsAndUnorderedAccessViews(m_TargetCount, m_Targets, m_pDepth,
                                                              static_cast<UINT>(First - Outputs.begin()), static_cast<UINT>(Last - First),
                                                              &*First, nullptr);
    }
    else
    {
        m_pContext->OMSetRenderTargets(m_TargetCount, m_Targets, m_pDepth);
    }

    m_bTargetsDirty = false;
    m_PixelOutputs.m_bDirty = false;
}

} // namespace tp::rhi
