#include "libtp/rhi/BindingAudit.h"

#include <algorithm>

#include <wrl/client.h>

namespace tp::rhi
{

using Microsoft::WRL::ComPtr;

static constexpr StageMask kStages[] = { StageMask_Vertex, StageMask_Pixel, StageMask_Geometry,
                                         StageMask_Domain, StageMask_Hull,  StageMask_Compute };

// ---- What Direct3D has ---------------------------------------------------------------------------------------------

/** @brief Each stage has a call of its own; they come in the order of kStages. */
template <typename T>
using GetFunction = void (STDMETHODCALLTYPE ID3D11DeviceContext::*)(UINT, UINT, T**);

template <typename T, size_t Count>
static ComPtr<T> GetBound(ID3D11DeviceContext& Context, const GetFunction<T> (&Functions)[Count], StageMask Stage, uint32_t Register)
{
    const auto Place = std::find(std::begin(kStages), std::end(kStages), Stage) - std::begin(kStages);
    ComPtr<T> Result;
    (Context.*Functions[Place])(Register, 1, &Result);

    return Result;
}

static ComPtr<ID3D11ShaderResourceView> GetResource(ID3D11DeviceContext& Context, StageMask Stage, uint32_t Register)
{
    using Source = ID3D11DeviceContext;

    static constexpr GetFunction<ID3D11ShaderResourceView> kFunctions[] = {
        &Source::VSGetShaderResources, &Source::PSGetShaderResources, &Source::GSGetShaderResources,
        &Source::DSGetShaderResources, &Source::HSGetShaderResources, &Source::CSGetShaderResources,
    };

    return GetBound(Context, kFunctions, Stage, Register);
}

static ComPtr<ID3D11SamplerState> GetSampler(ID3D11DeviceContext& Context, StageMask Stage, uint32_t Register)
{
    using Source = ID3D11DeviceContext;

    static constexpr GetFunction<ID3D11SamplerState> kFunctions[] = {
        &Source::VSGetSamplers, &Source::PSGetSamplers, &Source::GSGetSamplers,
        &Source::DSGetSamplers, &Source::HSGetSamplers, &Source::CSGetSamplers,
    };

    return GetBound(Context, kFunctions, Stage, Register);
}

static ComPtr<ID3D11Buffer> GetConstants(ID3D11DeviceContext& Context, StageMask Stage, uint32_t Register)
{
    using Source = ID3D11DeviceContext;

    static constexpr GetFunction<ID3D11Buffer> kFunctions[] = {
        &Source::VSGetConstantBuffers, &Source::PSGetConstantBuffers, &Source::GSGetConstantBuffers,
        &Source::DSGetConstantBuffers, &Source::HSGetConstantBuffers, &Source::CSGetConstantBuffers,
    };

    return GetBound(Context, kFunctions, Stage, Register);
}

/** @brief A pixel shader's outputs share their registers with the targets. */
static ComPtr<ID3D11UnorderedAccessView> GetOutput(ID3D11DeviceContext& Context, StageMask Stage, uint32_t Register)
{
    ComPtr<ID3D11UnorderedAccessView> Result;

    if (Stage == StageMask_Compute)
    {
        Context.CSGetUnorderedAccessViews(Register, 1, &Result);
    }
    else
    {
        Context.OMGetRenderTargetsAndUnorderedAccessViews(0, nullptr, nullptr, Register, 1, &Result);
    }

    return Result;
}

// ---- What the shaders want -----------------------------------------------------------------------------------------

void BindingAudit::EndEvent(void)
{
    if (!m_Passes.empty())
    {
        m_Passes.pop_back();
    }
}

BindingAudit::Input& BindingAudit::Find(Kind What, const std::string& Name)
{
    const std::wstring Pass = m_Passes.empty() ? std::wstring() : m_Passes.back();
    Input& Result = m_Inputs[{ Pass, What, Name }];

    Result.m_Pass = Pass;
    Result.m_Kind = What;
    Result.m_Name = Name;

    return Result;
}

void BindingAudit::AddShader(Plan& Target, const Shader& Source)
{
    const ShaderReflection& Reflection = Source.GetReflection();
    const StageMask Stage = Source.GetStage();
    const std::string* const pName = &Source.GetName();

    const auto Add = [&](Kind What, const std::string& Name, uint32_t Register, uint32_t Offset = 0, uint32_t Size = 0)
    { Target.m_Wants.push_back({ &Find(What, Name), pName, Stage, Register, Offset, Size }); };

    for (const ShaderReflection::Binding& Resource : Reflection.m_Resources)
    {
        Add(Kind::Texture, Resource.m_Name, Resource.m_Register);
    }

    for (const ShaderReflection::Binding& State : Reflection.m_Samplers)
    {
        Add(Kind::Sampler, State.m_Name, State.m_Register);
    }

    for (const ShaderReflection::Binding& Output : Reflection.m_Outputs)
    {
        Add(Kind::Output, Output.m_Name, Output.m_Register);
    }

    for (const ShaderReflection::ConstantBuffer& Constants : Reflection.m_ConstantBuffers)
    {
        Add(Kind::Constants, Constants.m_Name, Constants.m_Register);
        Add(Kind::ShortConstants, Constants.m_Name, Constants.m_Register, 0, Constants.m_Size);

        for (const ShaderReflection::Variable& Variable : Constants.m_Variables)
        {
            if (Variable.m_bIsUsed)
            {
                Add(Kind::ZeroConstant, Constants.m_Name + "." + Variable.m_Name, Constants.m_Register, Variable.m_Offset, Variable.m_Size);
            }
        }
    }
}

BindingAudit::Plan& BindingAudit::FindPlan(const PipelineState& State)
{
    const auto [Place, bIsNew] = m_Plans.try_emplace({ m_Passes.empty() ? std::wstring() : m_Passes.back(), &State });
    Plan& Result = Place->second;

    if (!bIsNew)
    {
        return Result;
    }

    const_cast<PipelineState&>(State).AddRef();
    Result.m_State = RefPtr<PipelineState>::Adopt(const_cast<PipelineState*>(&State));

    for (const StageMask Stage : kStages)
    {
        if (const Shader* const pSource = State.GetShader(Stage); pSource != nullptr)
        {
            AddShader(Result, *pSource);
        }
    }

    if (const Shader* const pVertex = State.GetShader(StageMask_Vertex); pVertex != nullptr)
    {
        Result.m_VertexShader = pVertex->GetName();

        for (const ShaderReflection::Input& Wanted : pVertex->GetReflection().m_Inputs)
        {
            Result.m_Streams.push_back(&Find(Kind::VertexStream, Wanted.m_Semantic + std::to_string(Wanted.m_SemanticIndex)));
        }
    }

    return Result;
}

// ---- The comparison ------------------------------------------------------------------------------------------------

bool BindingAudit::AreConstantsMissing(ID3D11Buffer* Bound, const Want& Wanted) const
{
    const auto Found = m_Constants.find(Bound);

    if (Bound == nullptr || Found == m_Constants.end())
    {
        return false; // that a buffer is not there is said once, and not for each of its numbers
    }

    const uint8_t* const pMemory = Found->second.m_pBuffer->PeekMemory(Found->second.m_Version);

    if (pMemory == nullptr || Wanted.m_Offset + Wanted.m_Size > Found->second.m_pBuffer->GetSize())
    {
        return false;
    }

    return std::all_of(pMemory + Wanted.m_Offset, pMemory + Wanted.m_Offset + Wanted.m_Size, [](uint8_t Byte) { return Byte == 0; });
}

bool BindingAudit::IsMissing(ID3D11DeviceContext& Context, const Want& Wanted) const
{
    switch (Wanted.m_pInput->m_Kind)
    {
    case Kind::Texture:
        return GetResource(Context, Wanted.m_Stage, Wanted.m_Register) == nullptr;
    case Kind::Sampler:
        return GetSampler(Context, Wanted.m_Stage, Wanted.m_Register) == nullptr;
    case Kind::Output:
        return GetOutput(Context, Wanted.m_Stage, Wanted.m_Register) == nullptr;
    case Kind::Constants:
        return GetConstants(Context, Wanted.m_Stage, Wanted.m_Register) == nullptr;
    case Kind::ShortConstants:
    {
        const ComPtr<ID3D11Buffer> Bound = GetConstants(Context, Wanted.m_Stage, Wanted.m_Register);
        D3D11_BUFFER_DESC Desc = {};

        if (Bound != nullptr)
        {
            Bound->GetDesc(&Desc);
        }

        return Bound != nullptr && Desc.ByteWidth < Wanted.m_Size;
    }
    case Kind::ZeroConstant:
        return AreConstantsMissing(GetConstants(Context, Wanted.m_Stage, Wanted.m_Register).Get(), Wanted);
    default:
        return false;
    }
}

void BindingAudit::Check(ID3D11DeviceContext& Context, const PipelineState& State)
{
    Plan& Known = FindPlan(State);
    ++m_CheckedCount;

    for (const Want& Wanted : Known.m_Wants)
    {
        Input& Asked = *Wanted.m_pInput;
        ++Asked.m_WantedCount;

        // A constant that was not 0 once is filled by somebody.
        const bool bIsSettled = Asked.m_Kind == Kind::ZeroConstant && Asked.m_MissingCount + 1 < Asked.m_WantedCount;

        if (!bIsSettled && IsMissing(Context, Wanted))
        {
            ++Asked.m_MissingCount;
            Asked.m_Shaders.insert(*Wanted.m_pShader);
        }
    }

    for (Input* const pStream : Known.m_Streams)
    {
        ++pStream->m_WantedCount;
    }

    for (const uint32_t Slot : m_EmptySlots)
    {
        if (Slot < Known.m_Streams.size())
        {
            ++Known.m_Streams[Slot]->m_MissingCount;
            Known.m_Streams[Slot]->m_Shaders.insert(Known.m_VertexShader);
        }
    }

    m_EmptySlots.clear();
}

std::vector<BindingAudit::Input> BindingAudit::GetMissing(void) const
{
    std::vector<Input> Result;

    for (const auto& [Key, One] : m_Inputs)
    {
        const bool bIsMissing = One.m_Kind == Kind::ZeroConstant ? One.m_MissingCount == One.m_WantedCount : One.m_MissingCount > 0;

        if (bIsMissing && One.m_WantedCount > 0)
        {
            Result.push_back(One);
        }
    }

    return Result;
}

} // namespace tp::rhi
