#include "libtp/rhi/Shader.h"

#include <algorithm>

#include <d3d11shader.h>
#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

const ShaderReflection::Variable* ShaderReflection::ConstantBuffer::FindVariable(const char* Name) const noexcept
{
    const auto Found = std::find_if(m_Variables.begin(), m_Variables.end(), [Name](const Variable& One) { return One.m_Name == Name; });

    return Found != m_Variables.end() ? &*Found : nullptr;
}

static ShaderReflection::ConstantBuffer ReadConstantBuffer(ID3D11ShaderReflectionConstantBuffer& Source,
                                                           const D3D11_SHADER_BUFFER_DESC& Desc, uint32_t Register)
{
    ShaderReflection::ConstantBuffer Result = { Desc.Name, Register, Desc.Size, {} };

    for (UINT Index = 0; Index < Desc.Variables; ++Index)
    {
        ID3D11ShaderReflectionVariable* Variable = Source.GetVariableByIndex(Index);
        D3D11_SHADER_VARIABLE_DESC VariableDesc = {};
        D3D11_SHADER_TYPE_DESC TypeDesc = {};

        if (SUCCEEDED(Variable->GetDesc(&VariableDesc)) && SUCCEEDED(Variable->GetType()->GetDesc(&TypeDesc)))
        {
            const bool IsInteger = TypeDesc.Type == D3D_SVT_INT || TypeDesc.Type == D3D_SVT_UINT || TypeDesc.Type == D3D_SVT_BOOL;
            const bool IsUsed = (VariableDesc.uFlags & D3D_SVF_USED) != 0;
            Result.m_Variables.push_back({ VariableDesc.Name, VariableDesc.StartOffset, VariableDesc.Size, IsInteger, IsUsed });
        }
    }

    return Result;
}

bool ShaderReflection::Initialize(std::span<const uint8_t> Bytecode)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> Reflector;
    D3D11_SHADER_DESC Desc = {};

    if (FAILED(D3DReflect(Bytecode.data(), Bytecode.size(), IID_PPV_ARGS(&Reflector))) || FAILED(Reflector->GetDesc(&Desc)))
    {
        return false;
    }

    for (UINT Index = 0; Index < Desc.BoundResources; ++Index)
    {
        D3D11_SHADER_INPUT_BIND_DESC Bound = {};
        Reflector->GetResourceBindingDesc(Index, &Bound);

        switch (Bound.Type)
        {
        case D3D_SIT_CBUFFER:
        {
            ID3D11ShaderReflectionConstantBuffer* Buffer = Reflector->GetConstantBufferByName(Bound.Name);
            D3D11_SHADER_BUFFER_DESC BufferDesc = {};

            if (SUCCEEDED(Buffer->GetDesc(&BufferDesc)))
            {
                m_ConstantBuffers.push_back(ReadConstantBuffer(*Buffer, BufferDesc, Bound.BindPoint));
            }

            break;
        }
        case D3D_SIT_SAMPLER:
            m_Samplers.push_back({ Bound.Name, Bound.BindPoint, Bound.BindCount });
            break;
        case D3D_SIT_TBUFFER:
        case D3D_SIT_TEXTURE:
        case D3D_SIT_STRUCTURED:
        case D3D_SIT_BYTEADDRESS:
            m_Resources.push_back({ Bound.Name, Bound.BindPoint, Bound.BindCount });
            break;
        default:
            m_Outputs.push_back({ Bound.Name, Bound.BindPoint, Bound.BindCount });
            break;
        }
    }

    for (UINT Index = 0; Index < Desc.InputParameters; ++Index)
    {
        D3D11_SIGNATURE_PARAMETER_DESC Parameter = {};
        Reflector->GetInputParameterDesc(Index, &Parameter);

        if (Parameter.SystemValueType == D3D_NAME_UNDEFINED)
        {
            m_Inputs.push_back({ Parameter.SemanticName, Parameter.SemanticIndex });
        }
    }

    Reflector->GetThreadGroupSize(&m_ThreadGroupSize[0], &m_ThreadGroupSize[1], &m_ThreadGroupSize[2]);

    return true;
}

bool Shader::Initialize(Device& Owner, StageMask Stage, std::span<const uint8_t> Bytecode, SamplerNames Samplers)
{
    ID3D11Device& Direct3D = Owner.GetDirect3D();
    const void* Code = Bytecode.data();
    const SIZE_T Size = Bytecode.size();
    HRESULT Result = E_INVALIDARG;

    // Each stage has a call and an interface of its own.
    const auto Create = [this, Code, Size, &Direct3D]<typename T>(
                            HRESULT (STDMETHODCALLTYPE ID3D11Device::*Function)(const void*, SIZE_T, ID3D11ClassLinkage*, T**))
    {
        Microsoft::WRL::ComPtr<T> Created;
        const HRESULT Answer = (Direct3D.*Function)(Code, Size, nullptr, &Created);
        m_Shader = Created;

        return Answer;
    };

    switch (Stage)
    {
    case StageMask_Vertex:
        Result = Create(&ID3D11Device::CreateVertexShader);
        break;
    case StageMask_Pixel:
        Result = Create(&ID3D11Device::CreatePixelShader);
        break;
    case StageMask_Geometry:
        Result = Create(&ID3D11Device::CreateGeometryShader);
        break;
    case StageMask_Domain:
        Result = Create(&ID3D11Device::CreateDomainShader);
        break;
    case StageMask_Hull:
        Result = Create(&ID3D11Device::CreateHullShader);
        break;
    case StageMask_Compute:
        Result = Create(&ID3D11Device::CreateComputeShader);
        break;
    }

    if (FAILED(Result))
    {
        capgras::Log("Direct3D refused a shader of stage %u: 0x%08lX", static_cast<uint32_t>(Stage), Result);
        return false;
    }

    m_Stage = Stage;
    m_SamplerNames = std::move(Samplers);

    if (Stage == StageMask_Vertex)
    {
        m_Bytecode.assign(Bytecode.begin(), Bytecode.end());
    }

    return m_Reflection.Initialize(Bytecode);
}

} // namespace tp::rhi
