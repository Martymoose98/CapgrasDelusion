#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "libtp/rhi/Resources.h"

namespace tp::rhi
{

/** @brief Which registers a shader reads and writes, by name. Class name from RTTI; made by 0x1407A4B00 (read) with D3DReflect. */
class ShaderReflection
{
public:
    /** @brief One number, vector or matrix of a constant buffer. */
    struct Variable
    {
        std::string m_Name;
        uint32_t m_Offset;
        uint32_t m_Size;
        bool m_bIsInteger; // or a bool; else a float
        bool m_bIsUsed;    // by the shader's code; a buffer is declared as a whole
    };

    struct ConstantBuffer
    {
        std::string m_Name;
        uint32_t m_Register;
        uint32_t m_Size;
        std::vector<Variable> m_Variables;

        /** @brief Null when there is none of that name. */
        const Variable* FindVariable(const char* Name) const noexcept;
    };

    /** @brief A texture, a buffer or a sampler, for reading or writing. */
    struct Binding
    {
        std::string m_Name;
        uint32_t m_Register;
        uint32_t m_Count;
    };

    /** @brief What a vertex shader takes from a vertex buffer. */
    struct Input
    {
        std::string m_Semantic; // "TEXCOORD"
        uint32_t m_SemanticIndex;
    };

    bool Initialize(std::span<const uint8_t> Bytecode);

    std::vector<Input> m_Inputs; // without those that Direct3D makes itself
    std::vector<ConstantBuffer> m_ConstantBuffers;
    std::vector<Binding> m_Resources;
    std::vector<Binding> m_Outputs; // unordered access
    std::vector<Binding> m_Samplers;
    uint32_t m_ThreadGroupSize[3] = {}; // of a compute shader
};

/**
 * @brief A shader of any stage. Class name from RTTI. Retail reads its own container (TPSB) here; ours takes what tp::gx::ResShader finds
 * in it.
 */
class Shader final : public ReferenceObject
{
public:
    /** @brief The name of a texture and the name of the sampler that reads it; the container says it, Direct3D's bytecode does not. */
    using SamplerNames = std::vector<std::pair<std::string, std::string>>;

    /** @brief 0x1407A45E0 (read). */
    bool Initialize(Device& Owner, StageMask Stage, std::span<const uint8_t> Bytecode, SamplerNames Samplers = {});

    /** @brief The file that it comes from, for people; empty for one of ours. */
    void SetName(const char* Name) { m_Name = Name; }
    const std::string& GetName(void) const noexcept { return m_Name; }

    StageMask GetStage(void) const noexcept { return m_Stage; }
    const ShaderReflection& GetReflection(void) const noexcept { return m_Reflection; }
    const SamplerNames& GetSamplerNames(void) const noexcept { return m_SamplerNames; }

    /** @brief The object for its own stage; null for any other. */
    ID3D11VertexShader* GetVertexShader(void) const noexcept { return Get<ID3D11VertexShader>(StageMask_Vertex); }
    ID3D11PixelShader* GetPixelShader(void) const noexcept { return Get<ID3D11PixelShader>(StageMask_Pixel); }
    ID3D11GeometryShader* GetGeometryShader(void) const noexcept { return Get<ID3D11GeometryShader>(StageMask_Geometry); }
    ID3D11DomainShader* GetDomainShader(void) const noexcept { return Get<ID3D11DomainShader>(StageMask_Domain); }
    ID3D11HullShader* GetHullShader(void) const noexcept { return Get<ID3D11HullShader>(StageMask_Hull); }
    ID3D11ComputeShader* GetComputeShader(void) const noexcept { return Get<ID3D11ComputeShader>(StageMask_Compute); }

    /** @brief What an input layout is checked against; empty for any but a vertex shader. */
    std::span<const uint8_t> GetBytecode(void) const noexcept { return m_Bytecode; }

private:
    template <typename T>
    T* Get(StageMask Stage) const noexcept
    {
        return m_Stage == Stage ? static_cast<T*>(m_Shader.Get()) : nullptr;
    }

    std::string m_Name;
    StageMask m_Stage = StageMask_Vertex;
    ShaderReflection m_Reflection;
    SamplerNames m_SamplerNames;
    std::vector<uint8_t> m_Bytecode;
    Microsoft::WRL::ComPtr<ID3D11DeviceChild> m_Shader; // +0x78
};

} // namespace tp::rhi
