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

/** @brief A place in a subresource. The three numbers that 0x14079C3D0 takes (read). */
struct TexelOffset
{
    uint32_t m_X = 0;
    uint32_t m_Y = 0;
    uint32_t m_Z = 0;
};

/** @brief How large a box is. The same (read). */
struct TexelExtent
{
    uint32_t m_Width = 1;
    uint32_t m_Height = 1;
    uint32_t m_Depth = 1;
};

/** @brief A texture. Class name from RTTI; slots 3, 4 and 6 of its vtable (0x140CD57B0) are Map, Unmap and GetSubresourceLayout. */
class Texture final : public ReferenceObject
{
public:
    /** @brief 0x14079E400 (read). Returns false when Direct3D refuses. */
    bool Initialize(Device& Owner, const ObjectName& Name, const TextureDesc& Desc);

    /** @brief A swap chain's first buffer. 0x14079E960 (read). */
    bool InitializeBackBuffer(Device& Owner, const ObjectName& Name, const Swapchain& Source);

    /** @brief Lets go of Direct3D's texture; who holds this object keeps it for the next InitializeBackBuffer. */
    void ReleaseBackBuffer(void) noexcept { m_Resource.Reset(); }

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

    /** @brief The memory of an upload or a readback texture, to look at: what the last replayed CommandList::ReadTexture has found. */
    const uint8_t* GetMemory(void) const noexcept { return m_Memory.data(); }

    /** @brief Copies what the GPU has written into the memory; for TextureUsage::Readback. It waits for the GPU. 0x14079EB00 (read). */
    void ReadBack(ID3D11DeviceContext& Context);

private:
    void ComputeLayouts(void);

    /** @brief The rows of a subresource, between its memory and Direct3D's. */
    void CopyRows(const SubresourceLayout& Layout, const D3D11_MAPPED_SUBRESOURCE& Mapped, bool IsUpload);

    TextureDesc m_Desc;
    Microsoft::WRL::ComPtr<ID3D11Resource> m_Resource;
    std::vector<SubresourceLayout> m_Layouts;
    std::vector<uint8_t> m_Memory;
    bool m_bMapped = false;
    bool m_bDirty = false;
};

/** @brief The part of a texture that a view shows. Retail's description of a view, 20 bytes (0x1407A2FB0, read). */
struct ViewRange
{
    uint32_t m_FirstMip = 0;
    uint32_t m_MipCount = 0; // 0: all from the first one on
    uint32_t m_FirstLayer = 0;
    uint32_t m_LayerCount = 0; // the same; the faces of a cube count one by one for a target, but not for a shader
    bool m_bStencil = false;   // the stencil of a depth texture instead of the depth
};

/** @brief One mip of a texture as a target, one layer or several. Class name from RTTI. */
class RenderTargetView final : public ReferenceObject
{
public:
    /**
     * @brief 0x1407A2DB0 (read).
     * @param ViewFormat another format of the same family, such as the sRGB form of a back buffer; Unknown for the texture's own.
     */
    bool Initialize(Device& Owner, Texture& Target, Format ViewFormat = Format::Unknown, const ViewRange& Range = {});

    ID3D11RenderTargetView* GetView(void) const noexcept { return m_View.Get(); }

    /** @brief Lets go of Direct3D's view, for a back buffer that gets another size; after that Initialize makes it anew. Ours. */
    void ReleaseView(void) noexcept { m_View.Reset(); }

private:
    RefPtr<Texture> m_Texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_View;
};

/** @brief One mip of a texture as the depth of a pass, one layer or several. Class name from RTTI. */
class DepthStencilView final : public ReferenceObject
{
public:
    /** @brief 0x1407A2B40 (read). */
    bool Initialize(Device& Owner, Texture& Target, const ViewRange& Range = {});

    ID3D11DepthStencilView* GetView(void) const noexcept { return m_View.Get(); }

private:
    RefPtr<Texture> m_Texture;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_View;
};

/** @brief The bits of BufferDesc::m_Flags (0x1407A1AE0, read). A buffer is only one of vertices, indices and constants. */
enum BufferFlag : uint32_t
{
    BufferFlag_UnorderedAccess = 4,
    BufferFlag_Vertex = 8,
    BufferFlag_Index = 0x10,
    BufferFlag_Constant = 0x20,
    BufferFlag_Indirect = 0x40, // holds the arguments of draws or dispatches
    BufferFlag_ShaderResource = 0x80,
};

/** @brief Who writes a buffer and who reads it (0x140CD6000, read). */
enum class BufferMemory : uint32_t
{
    Default = 0, // the GPU both
    Dynamic = 1, // the CPU writes
    Readback = 2, // the CPU reads what was copied into it
};

/** @brief Retail's description of a buffer, 64 bytes (at Buffer +0x90). The names are ours, and so are the initial values. */
struct BufferDesc
{
    uint32_t m_Flags = BufferFlag_Constant;
    uint32_t m_Size = 0;                  // of one version; rounded up to 16 for constants
    uint32_t m_VersionCount = 1;          // copies that can be written while others are still replayed
    const void* m_pInitialData = nullptr; // given: the buffer never changes and has no versions
    uint32_t m_Stride = 0;                // of one element of a structured buffer; 0 for plain bytes
    BufferMemory m_Memory = BufferMemory::Dynamic;
};

/**
 * @brief Constants, vertices, indices or anything a shader reads and writes; several versions of them behind one Direct3D buffer. Class
 * name from RTTI. A version is written as ordinary memory while commands are recorded; the replay copies it into Direct3D's buffer when
 * it is bound (0x1407A1A10, read).
 */
class Buffer final : public ReferenceObject
{
public:
    /** @brief 0x1407A1AE0 (read). */
    bool Initialize(Device& Owner, const BufferDesc& Desc);

    /** @brief A version to write into: the next time it is bound, it is copied. Null for a buffer without memory of its own. */
    uint8_t* GetMemory(uint32_t Version) noexcept;

    /** @brief The same, only to look at. Ours. */
    const uint8_t* PeekMemory(uint32_t Version) const noexcept
    {
        return Version < m_Dirty.size() ? m_Memory.data() + size_t{ m_Size } * Version : nullptr;
    }

    uint32_t GetSize(void) const noexcept { return m_Size; }
    uint32_t GetStride(void) const noexcept { return m_Stride; }

    /** @brief 0 for plain bytes, which shaders see as 32-bit numbers. */
    uint32_t GetElementCount(void) const noexcept { return m_Stride != 0 ? m_Size / m_Stride : 0; }
    ID3D11Buffer* GetBuffer(void) const noexcept { return m_Buffer.Get(); }

    /** @brief Copies a version into Direct3D's buffer, unless it is there already. On the replaying thread. */
    void FlushVersion(ID3D11DeviceContext& Context, uint32_t Version);

    /** @brief Copies what the GPU has written into the first version; for BufferMemory::Readback. 0x1407A1F10 (read). */
    void ReadBack(ID3D11DeviceContext& Context);

private:
    static constexpr uint32_t kNoVersion = 0xFFFFFFFF;

    uint32_t m_Size = 0;
    uint32_t m_Stride = 0;
    uint32_t m_BoundVersion = kNoVersion; // +0xDC: which one Direct3D's buffer holds
    std::vector<uint8_t> m_Memory;
    std::vector<uint8_t> m_Dirty; // by version; retail has one flag for all, +0xE1
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Buffer;
};

/** @brief What a shader reads: a texture or a buffer. Ours, so that a descriptor set can hold either. */
class ShaderResourceView : public ReferenceObject
{
public:
    ID3D11ShaderResourceView* GetView(void) const noexcept { return m_View.Get(); }

    /** @brief The buffer behind it, whose memory has to be copied over before it is read; null for a texture. */
    Buffer* GetBuffer(void) const noexcept { return m_Buffer.Get(); }

protected:
    RefPtr<Texture> m_Texture;
    RefPtr<Buffer> m_Buffer;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_View;
};

/** @brief A shader's view of a texture. Class name from RTTI. */
class TextureView final : public ShaderResourceView
{
public:
    /** @brief 0x1407A2FB0 (read). A depth format is read as the plain format of the same size. */
    bool Initialize(Device& Owner, Texture& Source, const ViewRange& Range = {});
};

/** @brief A shader's view of a whole buffer: structures, or plain bytes. Class name from RTTI. */
class BufferView final : public ShaderResourceView
{
public:
    /** @brief 0x1407A2960 (read). */
    bool Initialize(Device& Owner, Buffer& Source);
};

/** @brief What a shader writes: one mip of a texture, or a buffer. Class name from RTTI. */
class UnorderedAccessView final : public ReferenceObject
{
public:
    /** @brief 0x1407A33B0 (read). */
    bool Initialize(Device& Owner, Texture& Target, uint32_t Mip = 0);

    /** @brief 0x1407A3240 (read). */
    bool Initialize(Device& Owner, Buffer& Target);

    ID3D11UnorderedAccessView* GetView(void) const noexcept { return m_View.Get(); }

private:
    RefPtr<Texture> m_Texture;
    RefPtr<Buffer> m_Buffer;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_View;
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

/** @brief One version of a buffer as vertices. Class name from RTTI. */
class VertexBufferView final : public ReferenceObject
{
public:
    /** @brief Made by 0x14079BCD0 (read at its callers). */
    bool Initialize(Device& Owner, Buffer& Source, uint32_t Version, uint32_t Stride);

    Buffer& GetBuffer(void) const noexcept { return *m_Buffer; }
    uint32_t GetVersion(void) const noexcept { return m_Version; }
    uint32_t GetStride(void) const noexcept { return m_Stride; }

private:
    RefPtr<Buffer> m_Buffer;
    uint32_t m_Version = 0;
    uint32_t m_Stride = 0;
};

/** @brief One version of a buffer as indices of 2 or 4 bytes. Class name from RTTI. */
class IndexBufferView final : public ReferenceObject
{
public:
    /** @brief Made by 0x14079ACD0 (read at its callers). */
    bool Initialize(Device& Owner, Buffer& Source, uint32_t Version, uint32_t IndexSize);

    Buffer& GetBuffer(void) const noexcept { return *m_Buffer; }
    uint32_t GetVersion(void) const noexcept { return m_Version; }
    DXGI_FORMAT GetFormat(void) const noexcept { return m_Format; }

private:
    RefPtr<Buffer> m_Buffer;
    uint32_t m_Version = 0;
    DXGI_FORMAT m_Format = DXGI_FORMAT_R16_UINT;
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

/**
 * @brief The targets of a pass: up to eight colours and a depth. Class name from RTTI; the layout (count +0xA4, colours +0xA8,
 * depth +0xE8) is read in 0x14079C220.
 */
class DrawLump final : public ReferenceObject
{
public:
    static constexpr uint32_t kMaxTargets = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;

    explicit DrawLump(std::span<const RefPtr<RenderTargetView>> Targets, RefPtr<DepthStencilView> Depth = {})
        : m_Targets(Targets.begin(), Targets.end()), m_Depth(std::move(Depth))
    {
    }

    const std::vector<RefPtr<RenderTargetView>>& GetTargets(void) const noexcept { return m_Targets; }

    /** @brief Null for a pass without one. */
    ID3D11DepthStencilView* GetDepthView(void) const noexcept { return m_Depth ? m_Depth->GetView() : nullptr; }

private:
    std::vector<RefPtr<RenderTargetView>> m_Targets;
    RefPtr<DepthStencilView> m_Depth;
};

} // namespace tp::rhi
