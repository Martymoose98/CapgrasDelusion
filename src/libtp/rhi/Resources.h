#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <d3d11_1.h>
#include <wrl/client.h>

#include "libtp/rhi/Format.h"
#include "libtp/rhi/ReferenceObject.h"

namespace tp::rhi
{

class Device;
class Swapchain;

/** @brief Shader stages as one mask. The bits are read (the binders at 0x1407A7440 and 0x1407A7580); which is which is inferred. */
enum StageMask : uint32_t
{
    StageMask_Vertex = 1,
    StageMask_Pixel = 2,
    StageMask_Geometry = 4,
    StageMask_Domain = 8,
    StageMask_Hull = 16,
    StageMask_Compute = 32,
};

/** @brief tp::rhi's texture types; 0x140CE2D58 maps a file's dimension to them. */
enum class TextureType : uint32_t
{
    Unknown = 0,
    Texture1D = 2,
    Texture2D = 3,
    Texture3D = 4,
    Cube = 5,
};

/** @brief Read in the texture's creation, 0x14079E400, which refuses 1. */
enum class TextureUsage : uint32_t
{
    Default = 0,
    Readback = 2,
    Upload = 3,
};

/** @brief The bits of TextureDesc::m_Flags (0x14079E400, read). */
enum TextureFlag : uint32_t
{
    TextureFlag_RenderTarget = 1,
    TextureFlag_DepthStencil = 2,
    TextureFlag_UnorderedAccess = 4,
    TextureFlag_ShaderResource = 0x80,
    TextureFlag_CopySource_maybe = 0x100, // what 0x1407DC820 gives its upload texture
};

/** @brief The part of retail's description (at Texture +0x80) that is understood. */
struct TextureDesc
{
    TextureType m_Type = TextureType::Texture2D;
    uint32_t m_Flags = TextureFlag_ShaderResource;
    TextureUsage m_Usage = TextureUsage::Default;
    uint32_t m_Width = 1;
    uint32_t m_Height = 1;
    uint32_t m_DepthOrArraySize = 1; // slices of a 3D texture, else layers; a cube counts as one
    uint32_t m_MipCount = 1;
    Format m_Format = Format::Unknown;
    uint32_t m_SampleCount = 1;
};

/** @brief Where one subresource lies in an upload texture's memory. */
struct SubresourceLayout
{
    uint64_t m_Offset = 0;
    uint32_t m_Depth = 0;
    uint32_t m_RowCount = 0; // rows of blocks for the BC formats
    uint64_t m_RowPitch = 0;
    uint64_t m_SlicePitch = 0;
};

/** @brief A texture. Class name from RTTI; slots 3, 4 and 6 of its vtable (0x140CD57B0) are Map, Unmap and GetSubresourceLayout. */
class Texture final : public ReferenceObject
{
public:
    /** @brief 0x14079E400 (read). Returns false when Direct3D refuses. */
    bool Initialize(Device& Owner, const ObjectName& Name, const TextureDesc& Desc);

    /** @brief A swap chain's first buffer. 0x14079E960 (read). */
    bool InitializeBackBuffer(Device& Owner, const ObjectName& Name, const Swapchain& Source);

    const TextureDesc& GetDesc(void) const noexcept { return m_Desc; }
    ID3D11Resource* GetResource(void) const noexcept { return m_Resource.Get(); }
    uint32_t GetSubresourceCount(void) const noexcept { return static_cast<uint32_t>(m_Layouts.size()); }

    /**
     * @brief The memory of an upload texture, or null. It is ordinary memory: the replay copies it into Direct3D's texture before
     * the first copy that reads it. 0x14079EAE0 and 0x14079EDF0 (read).
     */
    uint8_t* Map(void) noexcept;
    void Unmap(void) noexcept;

    /** @brief 0x14079E3B0 (inferred from its use in 0x1407DC820). */
    const SubresourceLayout& GetSubresourceLayout(uint32_t Index) const noexcept { return m_Layouts[Index]; }

    /** @brief Copies what was written through Map into the staging texture, on the replaying thread. 0x14079DF20 (read). */
    void FlushMapped(ID3D11DeviceContext& Context);

private:
    void ComputeLayouts(void);

    TextureDesc m_Desc;
    Microsoft::WRL::ComPtr<ID3D11Resource> m_Resource;
    std::vector<SubresourceLayout> m_Layouts;
    std::vector<uint8_t> m_Memory;
    bool m_bMapped = false;
    bool m_bDirty = false;
};

/** @brief A shader's view of a whole texture. Class name from RTTI. Retail also takes a range of mips and layers. */
class TextureView final : public ReferenceObject
{
public:
    /** @brief 0x1407A2FB0 (read). */
    bool Initialize(Device& Owner, Texture& Source);

    ID3D11ShaderResourceView* GetView(void) const noexcept { return m_View.Get(); }

private:
    RefPtr<Texture> m_Texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
};

/** @brief A 2D texture's first mip as a target. Class name from RTTI. Retail also handles the other types and single layers. */
class RenderTargetView final : public ReferenceObject
{
public:
    /** @brief 0x1407A2DB0 (read). */
    bool Initialize(Device& Owner, Texture& Target);

    ID3D11RenderTargetView* GetView(void) const noexcept { return m_View.Get(); }

private:
    RefPtr<Texture> m_Texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_View;
};

/**
 * @brief Constants for shaders, several versions of them behind one Direct3D buffer. Class name from RTTI. A version is written as
 * ordinary memory while commands are recorded; the replay copies it into Direct3D's buffer when it is bound (0x1407A1A10, read).
 */
class Buffer final : public ReferenceObject
{
public:
    /** @param Size of one version, a multiple of 16. */
    bool Initialize(Device& Owner, uint32_t Size, uint32_t VersionCount);

    uint8_t* GetMemory(uint32_t Version) noexcept { return m_Memory.data() + size_t{ m_Size } * Version; }
    ID3D11Buffer* GetBuffer(void) const noexcept { return m_Buffer.Get(); }

    /** @brief Copies a version into Direct3D's buffer. Retail skips it when that version is there already. */
    void FlushVersion(ID3D11DeviceContext& Context, uint32_t Version);

private:
    uint32_t m_Size = 0;
    std::vector<uint8_t> m_Memory;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
};

/** @brief One version of a buffer, for a shader. Class name from RTTI; the version is at +0x80 (0x1407A7580, read). */
class ConstantBufferView final : public ReferenceObject
{
public:
    bool Initialize(Device& Owner, Buffer& Source, uint32_t Version);

    Buffer& GetBuffer(void) const noexcept { return *m_Buffer; }
    uint32_t GetVersion(void) const noexcept { return m_Version; }

private:
    RefPtr<Buffer> m_Buffer;
    uint32_t m_Version = 0;
};

/** @brief Retail's description of a sampler, 52 bytes (0x1407A2050, read). The names are ours. */
struct SamplerDesc
{
    uint32_t m_bMinLinear = 1;
    uint32_t m_bMagLinear = 1;
    uint32_t m_bMipLinear = 1;
    uint32_t m_AddressU = 2; // 0 wrap, 1 mirror, 2 clamp, 3 border, 4 mirror once
    uint32_t m_AddressV = 2;
    uint32_t m_AddressW = 2;
    float m_MipBias = 0.0f;
    uint32_t m_MaxAnisotropy = 0; // not 0: anisotropic, whatever the first three say
    bool m_bCompare = false;
    uint32_t m_CompareFunction = 7; // 0 never, 1 equal, 2 not equal, 3 less, 4 less equal, 5 greater, 6 greater equal, 7 always
    float m_MinLod = 0.0f;
    float m_MaxLod = D3D11_FLOAT32_MAX;
    uint32_t m_BorderColor = 1; // 0 transparent black, 1 black, 2 white
};

static_assert(sizeof(SamplerDesc) == 52);

class Sampler final : public ReferenceObject
{
public:
    /** @brief 0x1407A2050 (read). */
    bool Initialize(Device& Owner, const SamplerDesc& Desc);

    ID3D11SamplerState* GetState(void) const noexcept { return m_State.Get(); }

private:
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_State;
};

/** @brief A vertex or pixel shader. Class name from RTTI. Retail reads its own container (TPSB); ours takes the DXBC itself. */
class Shader final : public ReferenceObject
{
public:
    bool Initialize(Device& Owner, StageMask Stage, std::span<const uint8_t> Bytecode);

    ID3D11VertexShader* GetVertexShader(void) const noexcept { return m_VertexShader.Get(); }
    ID3D11PixelShader* GetPixelShader(void) const noexcept { return m_PixelShader.Get(); }

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PixelShader;
};

/**
 * @brief Shaders and fixed state for a draw. Class name from RTTI. Retail builds the state objects from a large description and
 * shares them through PipelineStateManager; ours has the one set that a full-screen pass needs: no blending, no depth, no
 * culling, triangle list.
 */
class PipelineState final : public ReferenceObject
{
public:
    bool Initialize(Device& Owner, Shader& Vertex, Shader& Pixel);

    ID3D11BlendState* GetBlendState(void) const noexcept { return m_BlendState.Get(); }
    ID3D11DepthStencilState* GetDepthStencilState(void) const noexcept { return m_DepthStencilState.Get(); }
    ID3D11RasterizerState* GetRasterizerState(void) const noexcept { return m_RasterizerState.Get(); }
    const Shader& GetVertexShader(void) const noexcept { return *m_VertexShader; }
    const Shader& GetPixelShader(void) const noexcept { return *m_PixelShader; }
    D3D11_PRIMITIVE_TOPOLOGY GetTopology(void) const noexcept { return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; }

private:
    RefPtr<Shader> m_VertexShader;
    RefPtr<Shader> m_PixelShader;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_BlendState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_DepthStencilState;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_RasterizerState;
};

/** @brief The kinds of a descriptor set's elements. The numbers are read in 0x14079CF90; what they mean, in the binders. */
enum class DescriptorType : uint8_t
{
    ConstantBuffer = 1,
    UnorderedAccess = 2,
    ShaderResource = 3,
    Sampler = 4,
};

/**
 * @brief The resources a pipeline reads. Class name from RTTI. Retail splits it into a layout {register, count, stages} and the
 * objects; ours keeps both in one list and has no unordered access yet.
 */
class DescriptorSet final : public ReferenceObject
{
public:
    struct Element
    {
        DescriptorType m_Type;
        uint32_t m_Register;
        uint32_t m_Stages;
        RefPtr<TextureView> m_View;
        RefPtr<Sampler> m_Sampler;
        RefPtr<ConstantBufferView> m_Constants;
    };

    void SetConstants(uint32_t Register, uint32_t Stages, RefPtr<ConstantBufferView> View);
    void SetTexture(uint32_t Register, uint32_t Stages, RefPtr<TextureView> View);
    void SetSampler(uint32_t Register, uint32_t Stages, RefPtr<Sampler> State);

    const std::vector<Element>& GetElements(void) const noexcept { return m_Elements; }

private:
    std::vector<Element> m_Elements;
};

/**
 * @brief The targets of a pass: up to eight colours and a depth. Class name from RTTI; the layout (count +0xA4, colours +0xA8,
 * depth +0xE8) is read in 0x14079C220. Ours has no depth yet.
 */
class DrawLump final : public ReferenceObject
{
public:
    static constexpr uint32_t kMaxTargets = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;

    explicit DrawLump(std::span<const RefPtr<RenderTargetView>> Targets) : m_Targets(Targets.begin(), Targets.end()) {}

    const std::vector<RefPtr<RenderTargetView>>& GetTargets(void) const noexcept { return m_Targets; }

private:
    std::vector<RefPtr<RenderTargetView>> m_Targets;
};

} // namespace tp::rhi
