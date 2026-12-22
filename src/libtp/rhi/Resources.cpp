#include "libtp/rhi/Resources.h"

#include <algorithm>
#include <bit>
#include <cstring>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"
#include "libtp/rhi/Swapchain.h"

namespace tp::rhi
{

static constexpr uint32_t kCubeFaces = 6;

static bool Check(HRESULT Result, const char* What)
{
    if (FAILED(Result))
    {
        capgras::Log("Direct3D refused %s: 0x%08lX", What, Result);
    }

    return SUCCEEDED(Result);
}

static uint32_t GetLayerCount(const TextureDesc& Desc)
{
    return Desc.m_Type == TextureType::Cube ? Desc.m_DepthOrArraySize * kCubeFaces : Desc.m_DepthOrArraySize;
}

// ---- Texture -------------------------------------------------------------------------------------------------------

/** @brief A depth texture is made without saying what its bits mean, so that it can be read as well. In 0x14079E400 (read). */
static DXGI_FORMAT GetTypelessFormat(DXGI_FORMAT Value)
{
    switch (Value)
    {
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        return DXGI_FORMAT_R32G8X24_TYPELESS;
    case DXGI_FORMAT_D32_FLOAT:
        return DXGI_FORMAT_R32_TYPELESS;
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
        return DXGI_FORMAT_R24G8_TYPELESS;
    case DXGI_FORMAT_D16_UNORM:
        return DXGI_FORMAT_R16_TYPELESS;
    default:
        return Value;
    }
}

bool Texture::Initialize(Device& Owner, const ObjectName& Name, const TextureDesc& Desc)
{
    const bool IsDepth = (Desc.m_Flags & TextureFlag_DepthStencil) != 0;

    if (IsDepth && (Desc.m_Flags & (TextureFlag_RenderTarget | TextureFlag_UnorderedAccess)) != 0)
    {
        return false;
    }

    m_Desc = Desc;

    UINT BindFlags = 0;
    BindFlags |= (Desc.m_Flags & TextureFlag_ShaderResource) != 0 ? D3D11_BIND_SHADER_RESOURCE : 0;
    BindFlags |= (Desc.m_Flags & TextureFlag_RenderTarget) != 0 ? D3D11_BIND_RENDER_TARGET : 0;
    BindFlags |= IsDepth ? D3D11_BIND_DEPTH_STENCIL : 0;
    BindFlags |= (Desc.m_Flags & TextureFlag_UnorderedAccess) != 0 ? D3D11_BIND_UNORDERED_ACCESS : 0;

    UINT CpuFlags = 0;

    if (Desc.m_Usage == TextureUsage::Readback)
    {
        CpuFlags = D3D11_CPU_ACCESS_READ;
    }
    else if (Desc.m_Usage == TextureUsage::Upload)
    {
        CpuFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
    }

    const D3D11_USAGE Usage = Desc.m_Usage == TextureUsage::Default ? D3D11_USAGE_DEFAULT : D3D11_USAGE_STAGING;
    const DXGI_FORMAT DxgiFormat = IsDepth ? GetTypelessFormat(GetDxgiFormat(Desc.m_Format)) : GetDxgiFormat(Desc.m_Format);
    ID3D11Device& Direct3D = Owner.GetDirect3D();
    HRESULT Result = E_INVALIDARG;

    if (Desc.m_Type == TextureType::Texture2D || Desc.m_Type == TextureType::Cube)
    {
        // Staging textures may not be cubes; six layers hold the same bytes. Retail passes the flag anyway.
        const bool IsCube = Desc.m_Type == TextureType::Cube && Usage == D3D11_USAGE_DEFAULT;

        D3D11_TEXTURE2D_DESC Texture2D = {};
        Texture2D.Width = Desc.m_Width;
        Texture2D.Height = Desc.m_Type == TextureType::Cube ? Desc.m_Width : Desc.m_Height;
        Texture2D.MipLevels = Desc.m_MipCount;
        Texture2D.ArraySize = GetLayerCount(Desc);
        Texture2D.Format = DxgiFormat;
        Texture2D.SampleDesc.Count = Desc.m_SampleCount;
        Texture2D.Usage = Usage;
        Texture2D.BindFlags = BindFlags;
        Texture2D.CPUAccessFlags = CpuFlags;
        Texture2D.MiscFlags = IsCube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;

        Microsoft::WRL::ComPtr<ID3D11Texture2D> Created;
        Result = Direct3D.CreateTexture2D(&Texture2D, nullptr, &Created);
        m_Resource = Created;
    }
    else if (Desc.m_Type == TextureType::Texture3D)
    {
        D3D11_TEXTURE3D_DESC Texture3D = {};
        Texture3D.Width = Desc.m_Width;
        Texture3D.Height = Desc.m_Height;
        Texture3D.Depth = Desc.m_DepthOrArraySize;
        Texture3D.MipLevels = Desc.m_MipCount;
        Texture3D.Format = DxgiFormat;
        Texture3D.Usage = Usage;
        Texture3D.BindFlags = BindFlags;
        Texture3D.CPUAccessFlags = CpuFlags;

        Microsoft::WRL::ComPtr<ID3D11Texture3D> Created;
        Result = Direct3D.CreateTexture3D(&Texture3D, nullptr, &Created);
        m_Resource = Created;
    }
    else if (Desc.m_Type == TextureType::Texture1D)
    {
        const CD3D11_TEXTURE1D_DESC Texture1D(DxgiFormat, Desc.m_Width, Desc.m_DepthOrArraySize, Desc.m_MipCount, BindFlags, Usage,
                                              CpuFlags);
        Microsoft::WRL::ComPtr<ID3D11Texture1D> Created;
        Result = Direct3D.CreateTexture1D(&Texture1D, nullptr, &Created);
        m_Resource = Created;
    }

    if (!Check(Result, Name.Get()))
    {
        return false;
    }

    Owner.SetDebugName(*m_Resource.Get(), Name);
    ComputeLayouts();

    if (Usage == D3D11_USAGE_STAGING)
    {
        const SubresourceLayout& Last = m_Layouts.back();
        m_Memory.assign(static_cast<size_t>(Last.m_Offset + Last.m_SlicePitch * Last.m_Depth), 0);
    }

    return true;
}

bool Texture::InitializeBackBuffer(Device& Owner, const ObjectName& Name, const Swapchain& Source)
{
    if (!Check(Source.GetDxgi().GetBuffer(0, IID_PPV_ARGS(m_Resource.ReleaseAndGetAddressOf())), Name.Get()))
    {
        return false;
    }

    Owner.SetDebugName(*m_Resource.Get(), Name);

    m_Desc = TextureDesc();
    m_Desc.m_Flags = TextureFlag_ShaderResource | TextureFlag_RenderTarget;
    m_Desc.m_Width = Source.GetDesc().m_Width;
    m_Desc.m_Height = Source.GetDesc().m_Height;
    m_Desc.m_Format = Source.GetDesc().m_Format;
    ComputeLayouts();

    return true;
}

uint8_t* Texture::Map(void) noexcept
{
    if (m_Memory.empty())
    {
        return nullptr;
    }

    m_bMapped = true;

    return m_Memory.data();
}

void Texture::Unmap(void) noexcept
{
    if (m_bMapped)
    {
        m_bMapped = false;
        m_bDirty = true;
    }
}

void Texture::CopyRows(const SubresourceLayout& Layout, const D3D11_MAPPED_SUBRESOURCE& Mapped, bool IsUpload)
{
    const size_t RowSize = std::min<size_t>(static_cast<size_t>(Layout.m_RowPitch), Mapped.RowPitch);

    for (uint32_t Slice = 0; Slice < Layout.m_Depth; ++Slice)
    {
        uint8_t* Ours = m_Memory.data() + Layout.m_Offset + Layout.m_SlicePitch * Slice;
        uint8_t* Theirs = static_cast<uint8_t*>(Mapped.pData) + size_t{ Mapped.DepthPitch } * Slice;

        for (uint32_t Row = 0; Row < Layout.m_RowCount; ++Row)
        {
            memcpy(IsUpload ? Theirs : Ours, IsUpload ? Ours : Theirs, RowSize);
            Ours += Layout.m_RowPitch;
            Theirs += Mapped.RowPitch;
        }
    }
}

void Texture::FlushMapped(ID3D11DeviceContext& Context)
{
    if (!m_bDirty)
    {
        return;
    }

    m_bDirty = false;

    for (uint32_t Index = 0; Index < GetSubresourceCount(); ++Index)
    {
        D3D11_MAPPED_SUBRESOURCE Mapped = {};

        if (!Check(Context.Map(m_Resource.Get(), Index, D3D11_MAP_WRITE, 0, &Mapped), "to map an upload texture"))
        {
            return;
        }

        CopyRows(m_Layouts[Index], Mapped, true);
        Context.Unmap(m_Resource.Get(), Index);
    }
}

void Texture::ReadBack(ID3D11DeviceContext& Context)
{
    for (uint32_t Index = 0; Index < GetSubresourceCount() && m_Desc.m_Usage == TextureUsage::Readback; ++Index)
    {
        D3D11_MAPPED_SUBRESOURCE Mapped = {};

        if (!Check(Context.Map(m_Resource.Get(), Index, D3D11_MAP_READ, 0, &Mapped), "to read a texture"))
        {
            return;
        }

        CopyRows(m_Layouts[Index], Mapped, false);
        Context.Unmap(m_Resource.Get(), Index);
    }
}

/**
 * @brief Every mip of every layer, one after the other, rows without padding. Ours: 0x14079DAD0 does it for retail, but the
 * decompiler fails on it and it is not read yet.
 */
void Texture::ComputeLayouts(void)
{
    const FormatLayout Block = GetFormatLayout(GetDxgiFormat(m_Desc.m_Format));
    const bool IsVolume = m_Desc.m_Type == TextureType::Texture3D;
    const uint32_t LayerCount = IsVolume ? 1 : GetLayerCount(m_Desc);
    uint64_t Offset = 0;

    m_Layouts.clear();

    for (uint32_t Layer = 0; Layer < LayerCount; ++Layer)
    {
        for (uint32_t Mip = 0; Mip < m_Desc.m_MipCount; ++Mip)
        {
            const uint32_t Width = std::max(m_Desc.m_Width >> Mip, 1u);
            const uint32_t Height = std::max(m_Desc.m_Height >> Mip, 1u);

            SubresourceLayout Layout;
            Layout.m_Offset = Offset;
            Layout.m_Depth = IsVolume ? std::max(m_Desc.m_DepthOrArraySize >> Mip, 1u) : 1;
            Layout.m_RowCount = (Height + Block.m_BlockSize - 1) / Block.m_BlockSize;
            Layout.m_RowPitch = uint64_t{ (Width + Block.m_BlockSize - 1) / Block.m_BlockSize } * Block.m_BytesPerBlock;
            Layout.m_SlicePitch = Layout.m_RowPitch * Layout.m_RowCount;

            Offset += Layout.m_SlicePitch * Layout.m_Depth;
            m_Layouts.push_back(Layout);
        }
    }
}

// ---- Views of textures ---------------------------------------------------------------------------------------------

/** @brief The numbers of a range's end: what is asked for, but no more than there is. */
static uint32_t ClampCount(uint32_t First, uint32_t Count, uint32_t Total)
{
    const uint32_t Left = Total - First;

    return Count != 0 ? std::min(Count, Left) : Left;
}

/** @brief What a shader reads a format as: the two planes of a depth texture are formats of their own. 0x1407A2FB0 (read). */
static DXGI_FORMAT GetReadableFormat(DXGI_FORMAT Value, bool IsStencil)
{
    switch (Value)
    {
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        return IsStencil ? DXGI_FORMAT_X32_TYPELESS_G8X24_UINT : DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    case DXGI_FORMAT_D32_FLOAT:
        return IsStencil ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
        return IsStencil ? DXGI_FORMAT_X24_TYPELESS_G8_UINT : DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    case DXGI_FORMAT_D16_UNORM:
        return IsStencil ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R16_UNORM;
    default:
        return Value;
    }
}

static RefPtr<Texture> Hold(Texture& Source)
{
    Source.AddRef();

    return RefPtr<Texture>::Adopt(&Source);
}

static RefPtr<Buffer> Hold(Buffer& Source)
{
    Source.AddRef();

    return RefPtr<Buffer>::Adopt(&Source);
}

bool TextureView::Initialize(Device& Owner, Texture& Source, const ViewRange& Range)
{
    const TextureDesc& Desc = Source.GetDesc();
    const UINT Mip = std::min(Range.m_FirstMip, Desc.m_MipCount - 1);
    const UINT MipCount = ClampCount(Mip, Range.m_MipCount, Desc.m_MipCount);
    const UINT Layer = std::min(Range.m_FirstLayer, Desc.m_DepthOrArraySize - 1);
    const UINT LayerCount = ClampCount(Layer, Range.m_LayerCount, Desc.m_DepthOrArraySize);
    const DXGI_FORMAT Readable = GetReadableFormat(GetDxgiFormat(Desc.m_Format), Range.m_bStencil);
    const bool IsArray = Desc.m_DepthOrArraySize != 1;
    const bool HasSamples = Desc.m_SampleCount > 1;
    CD3D11_SHADER_RESOURCE_VIEW_DESC View;

    switch (Desc.m_Type)
    {
    case TextureType::Texture1D:
        View = CD3D11_SHADER_RESOURCE_VIEW_DESC(IsArray ? D3D11_SRV_DIMENSION_TEXTURE1DARRAY : D3D11_SRV_DIMENSION_TEXTURE1D, Readable, Mip,
                                                MipCount, Layer, LayerCount);
        break;
    case TextureType::Texture2D:
        View =
            CD3D11_SHADER_RESOURCE_VIEW_DESC(HasSamples ? (IsArray ? D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY : D3D11_SRV_DIMENSION_TEXTURE2DMS)
                                                        : (IsArray ? D3D11_SRV_DIMENSION_TEXTURE2DARRAY : D3D11_SRV_DIMENSION_TEXTURE2D),
                                             Readable, Mip, MipCount, Layer, LayerCount);
        break;
    case TextureType::Cube:
        // Retail makes a view of one cube even where the texture has several.
        View = CD3D11_SHADER_RESOURCE_VIEW_DESC(IsArray ? D3D11_SRV_DIMENSION_TEXTURECUBEARRAY : D3D11_SRV_DIMENSION_TEXTURECUBE, Readable,
                                                Mip, MipCount, Layer * kCubeFaces, LayerCount);
        break;
    default:
        View = CD3D11_SHADER_RESOURCE_VIEW_DESC(D3D11_SRV_DIMENSION_TEXTURE3D, Readable, Mip, MipCount);
        break;
    }

    m_Texture = Hold(Source);

    return Check(Owner.GetDirect3D().CreateShaderResourceView(Source.GetResource(), &View, &m_View), "a texture view");
}

/** @brief A mip and some layers of a texture as a target. For those the faces of a cube are layers like any other. */
struct TargetRange
{
    UINT m_Mip;
    UINT m_Layer;
    UINT m_LayerCount;
    bool m_bIsArray;

    TargetRange(const TextureDesc& Desc, const ViewRange& Range) noexcept
    {
        const uint32_t Total = GetLayerCount(Desc);
        m_Mip = std::min(Range.m_FirstMip, Desc.m_MipCount - 1);
        m_Layer = std::min(Range.m_FirstLayer, Total - 1);
        m_LayerCount = ClampCount(m_Layer, Range.m_LayerCount, Total);
        m_bIsArray = Total != 1;
    }
};

bool RenderTargetView::Initialize(Device& Owner, Texture& Target, Format ViewFormat, const ViewRange& Range)
{
    const TextureDesc& Desc = Target.GetDesc();
    const TargetRange Part(Desc, Range);
    const bool HasSamples = Desc.m_SampleCount > 1;
    D3D11_RTV_DIMENSION Dimension = D3D11_RTV_DIMENSION_TEXTURE3D;

    if (Desc.m_Type == TextureType::Texture1D)
    {
        Dimension = Part.m_bIsArray ? D3D11_RTV_DIMENSION_TEXTURE1DARRAY : D3D11_RTV_DIMENSION_TEXTURE1D;
    }
    else if (Desc.m_Type != TextureType::Texture3D)
    {
        Dimension = HasSamples ? (Part.m_bIsArray ? D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY : D3D11_RTV_DIMENSION_TEXTURE2DMS)
                               : (Part.m_bIsArray ? D3D11_RTV_DIMENSION_TEXTURE2DARRAY : D3D11_RTV_DIMENSION_TEXTURE2D);
    }

    const CD3D11_RENDER_TARGET_VIEW_DESC View(Dimension, GetDxgiFormat(ViewFormat == Format::Unknown ? Desc.m_Format : ViewFormat),
                                              Part.m_Mip, Part.m_Layer, Part.m_LayerCount);
    m_Texture = Hold(Target);

    return Check(Owner.GetDirect3D().CreateRenderTargetView(Target.GetResource(), &View, &m_View), "a render target view");
}

bool DepthStencilView::Initialize(Device& Owner, Texture& Target, const ViewRange& Range)
{
    const TextureDesc& Desc = Target.GetDesc();
    const TargetRange Part(Desc, Range);
    const bool HasSamples = Desc.m_SampleCount > 1;
    const D3D11_DSV_DIMENSION Dimension = HasSamples
                                              ? (Part.m_bIsArray ? D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY : D3D11_DSV_DIMENSION_TEXTURE2DMS)
                                              : (Part.m_bIsArray ? D3D11_DSV_DIMENSION_TEXTURE2DARRAY : D3D11_DSV_DIMENSION_TEXTURE2D);
    const CD3D11_DEPTH_STENCIL_VIEW_DESC View(Dimension, GetDxgiFormat(Desc.m_Format), Part.m_Mip, Part.m_Layer, Part.m_LayerCount);
    m_Texture = Hold(Target);

    return Check(Owner.GetDirect3D().CreateDepthStencilView(Target.GetResource(), &View, &m_View), "a depth view");
}

bool UnorderedAccessView::Initialize(Device& Owner, Texture& Target, uint32_t Mip)
{
    const TextureDesc& Desc = Target.GetDesc();
    const TargetRange Part(Desc, { Mip });
    D3D11_UAV_DIMENSION Dimension = D3D11_UAV_DIMENSION_TEXTURE3D;

    if (Desc.m_SampleCount > 1)
    {
        return false;
    }

    if (Desc.m_Type == TextureType::Texture1D)
    {
        Dimension = Part.m_bIsArray ? D3D11_UAV_DIMENSION_TEXTURE1DARRAY : D3D11_UAV_DIMENSION_TEXTURE1D;
    }
    else if (Desc.m_Type != TextureType::Texture3D)
    {
        Dimension = Part.m_bIsArray ? D3D11_UAV_DIMENSION_TEXTURE2DARRAY : D3D11_UAV_DIMENSION_TEXTURE2D;
    }

    const CD3D11_UNORDERED_ACCESS_VIEW_DESC View(Dimension, GetDxgiFormat(Desc.m_Format), Part.m_Mip, Part.m_Layer, Part.m_LayerCount);
    m_Texture = Hold(Target);

    return Check(Owner.GetDirect3D().CreateUnorderedAccessView(Target.GetResource(), &View, &m_View), "an unordered access view");
}

// ---- Buffer --------------------------------------------------------------------------------------------------------

bool Buffer::Initialize(Device& Owner, const BufferDesc& Desc)
{
    static constexpr uint32_t kConstantAlignment = 16;
    static constexpr uint32_t kExclusiveFlags = BufferFlag_Vertex | BufferFlag_Index | BufferFlag_Constant;

    if (std::popcount(Desc.m_Flags & kExclusiveFlags) > 1)
    {
        return false;
    }

    const bool IsFixed = Desc.m_pInitialData != nullptr;
    const bool IsShaderData = (Desc.m_Flags & (BufferFlag_ShaderResource | BufferFlag_UnorderedAccess)) != 0;
    const bool IsStructured = IsShaderData && Desc.m_Stride != 0 && (Desc.m_Flags & kExclusiveFlags) == 0;
    m_Size = (Desc.m_Flags & BufferFlag_Constant) != 0 ? (Desc.m_Size + kConstantAlignment - 1) / kConstantAlignment * kConstantAlignment
                                                       : Desc.m_Size;
    m_Stride = Desc.m_Stride;

    D3D11_BUFFER_DESC Direct3DDesc = {};
    Direct3DDesc.ByteWidth = m_Size;
    Direct3DDesc.StructureByteStride = IsStructured ? Desc.m_Stride : 0;
    Direct3DDesc.BindFlags |= (Desc.m_Flags & BufferFlag_Vertex) != 0 ? D3D11_BIND_VERTEX_BUFFER : 0;
    Direct3DDesc.BindFlags |= (Desc.m_Flags & BufferFlag_Index) != 0 ? D3D11_BIND_INDEX_BUFFER : 0;
    Direct3DDesc.BindFlags |= (Desc.m_Flags & BufferFlag_Constant) != 0 ? D3D11_BIND_CONSTANT_BUFFER : 0;
    Direct3DDesc.BindFlags |= (Desc.m_Flags & BufferFlag_ShaderResource) != 0 ? D3D11_BIND_SHADER_RESOURCE : 0;
    Direct3DDesc.BindFlags |= (Desc.m_Flags & BufferFlag_UnorderedAccess) != 0 ? D3D11_BIND_UNORDERED_ACCESS : 0;
    Direct3DDesc.MiscFlags |=
        IsShaderData ? (IsStructured ? D3D11_RESOURCE_MISC_BUFFER_STRUCTURED : D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS) : 0;
    Direct3DDesc.MiscFlags |= (Desc.m_Flags & BufferFlag_Indirect) != 0 ? D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS : 0;

    if (IsFixed)
    {
        // Ours: retail writes the data into a dynamic buffer once. Direct3D wants something that reads an immutable one.
        const bool CanChange = (Desc.m_Flags & BufferFlag_UnorderedAccess) != 0 || Direct3DDesc.BindFlags == 0;
        Direct3DDesc.Usage = CanChange ? D3D11_USAGE_DEFAULT : D3D11_USAGE_IMMUTABLE;
    }
    else if (Desc.m_Memory == BufferMemory::Dynamic)
    {
        Direct3DDesc.Usage = D3D11_USAGE_DYNAMIC;
        Direct3DDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    }
    else if (Desc.m_Memory == BufferMemory::Readback)
    {
        Direct3DDesc.Usage = D3D11_USAGE_STAGING;
        Direct3DDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        Direct3DDesc.BindFlags = 0;
        Direct3DDesc.MiscFlags = 0;
    }

    const bool HasMemory = !IsFixed && Desc.m_Memory != BufferMemory::Default;
    const D3D11_SUBRESOURCE_DATA Initial = { Desc.m_pInitialData, 0, 0 };
    m_Memory.assign(HasMemory ? size_t{ m_Size } * Desc.m_VersionCount : 0, 0);
    m_Dirty.assign(HasMemory ? Desc.m_VersionCount : 0, 1);

    return Check(Owner.GetDirect3D().CreateBuffer(&Direct3DDesc, IsFixed ? &Initial : nullptr, &m_Buffer), "a buffer");
}

uint8_t* Buffer::GetMemory(uint32_t Version) noexcept
{
    if (Version >= m_Dirty.size())
    {
        return nullptr;
    }

    m_Dirty[Version] = 1;

    return m_Memory.data() + size_t{ m_Size } * Version;
}

void Buffer::FlushVersion(ID3D11DeviceContext& Context, uint32_t Version)
{
    if (Version >= m_Dirty.size() || (m_BoundVersion == Version && m_Dirty[Version] == 0))
    {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE Mapped = {};

    if (Check(Context.Map(m_Buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped), "to map a buffer"))
    {
        m_Dirty[Version] = 0;
        m_BoundVersion = Version;
        memcpy(Mapped.pData, m_Memory.data() + size_t{ m_Size } * Version, m_Size);
        Context.Unmap(m_Buffer.Get(), 0);
    }
}

void Buffer::ReadBack(ID3D11DeviceContext& Context)
{
    D3D11_MAPPED_SUBRESOURCE Mapped = {};

    if (!m_Memory.empty() && Check(Context.Map(m_Buffer.Get(), 0, D3D11_MAP_READ, 0, &Mapped), "to read a buffer"))
    {
        memcpy(m_Memory.data(), Mapped.pData, m_Size);
        Context.Unmap(m_Buffer.Get(), 0);
    }
}

/** @brief How shaders see a buffer: element by element, or as 32-bit numbers. 0x1407A2960 and 0x1407A3240 (read). */
struct BufferRange
{
    DXGI_FORMAT m_Format;
    UINT m_ElementCount;
    bool m_bIsRaw;

    explicit BufferRange(const Buffer& Source) noexcept
        : m_Format(Source.GetElementCount() != 0 ? DXGI_FORMAT_UNKNOWN : DXGI_FORMAT_R32_TYPELESS),
          m_ElementCount(Source.GetElementCount() != 0 ? Source.GetElementCount() : Source.GetSize() / static_cast<UINT>(sizeof(uint32_t))),
          m_bIsRaw(Source.GetElementCount() == 0)
    {}
};

bool BufferView::Initialize(Device& Owner, Buffer& Source)
{
    const BufferRange Part(Source);
    const CD3D11_SHADER_RESOURCE_VIEW_DESC View(Source.GetBuffer(), Part.m_Format, 0, Part.m_ElementCount,
                                                Part.m_bIsRaw ? D3D11_BUFFEREX_SRV_FLAG_RAW : 0);
    m_Buffer = Hold(Source);

    return Check(Owner.GetDirect3D().CreateShaderResourceView(Source.GetBuffer(), &View, &m_View), "a buffer view");
}

bool UnorderedAccessView::Initialize(Device& Owner, Buffer& Target)
{
    const BufferRange Part(Target);
    const CD3D11_UNORDERED_ACCESS_VIEW_DESC View(Target.GetBuffer(), Part.m_Format, 0, Part.m_ElementCount,
                                                 Part.m_bIsRaw ? D3D11_BUFFER_UAV_FLAG_RAW : 0);
    m_Buffer = Hold(Target);

    return Check(Owner.GetDirect3D().CreateUnorderedAccessView(Target.GetBuffer(), &View, &m_View), "an unordered access view");
}

bool ConstantBufferView::Initialize(Device&, Buffer& Source, uint32_t Version)
{
    Source.AddRef();
    m_Buffer = RefPtr<Buffer>::Adopt(&Source);
    m_Version = Version;

    return true;
}

bool VertexBufferView::Initialize(Device&, Buffer& Source, uint32_t Version, uint32_t Stride)
{
    Source.AddRef();
    m_Buffer = RefPtr<Buffer>::Adopt(&Source);
    m_Version = Version;
    m_Stride = Stride;

    return true;
}

bool IndexBufferView::Initialize(Device&, Buffer& Source, uint32_t Version, uint32_t IndexSize)
{
    Source.AddRef();
    m_Buffer = RefPtr<Buffer>::Adopt(&Source);
    m_Version = Version;
    m_Format = IndexSize == sizeof(uint32_t) ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT;

    return true;
}

// ---- Sampler -------------------------------------------------------------------------------------------------------

bool Sampler::Initialize(Device& Owner, const SamplerDesc& Desc)
{
    static constexpr D3D11_COMPARISON_FUNC kCompareFunctions[] = {
        // 0x140CD6040 and 0x140CD6060
        D3D11_COMPARISON_NEVER,      D3D11_COMPARISON_EQUAL,   D3D11_COMPARISON_NOT_EQUAL,     D3D11_COMPARISON_LESS,
        D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_GREATER, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_ALWAYS,
    };
    static constexpr D3D11_TEXTURE_ADDRESS_MODE kAddressModes[] = {
        // 0x140CD6050
        D3D11_TEXTURE_ADDRESS_WRAP,   D3D11_TEXTURE_ADDRESS_MIRROR,      D3D11_TEXTURE_ADDRESS_CLAMP,
        D3D11_TEXTURE_ADDRESS_BORDER, D3D11_TEXTURE_ADDRESS_MIRROR_ONCE,
    };
    static constexpr float kBorderColors[][4] = { { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } };

    const auto GetFilter = [](uint32_t IsLinear) { return IsLinear != 0 ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT; };
    const D3D11_FILTER_REDUCTION_TYPE Reduction =
        Desc.m_bCompare ? D3D11_FILTER_REDUCTION_TYPE_COMPARISON : D3D11_FILTER_REDUCTION_TYPE_STANDARD;

    D3D11_SAMPLER_DESC State = {};
    State.Filter = Desc.m_MaxAnisotropy != 0 ? D3D11_ENCODE_ANISOTROPIC_FILTER(Reduction)
                                             : D3D11_ENCODE_BASIC_FILTER(GetFilter(Desc.m_bMinLinear), GetFilter(Desc.m_bMagLinear),
                                                                         GetFilter(Desc.m_bMipLinear), Reduction);
    State.AddressU = kAddressModes[Desc.m_AddressU];
    State.AddressV = kAddressModes[Desc.m_AddressV];
    State.AddressW = kAddressModes[Desc.m_AddressW];
    State.MipLODBias = Desc.m_MipBias;
    State.MaxAnisotropy = Desc.m_MaxAnisotropy;
    State.ComparisonFunc = kCompareFunctions[Desc.m_CompareFunction];
    memcpy(State.BorderColor, kBorderColors[Desc.m_BorderColor], sizeof(State.BorderColor));
    State.MinLOD = Desc.m_MinLod;
    State.MaxLOD = Desc.m_MaxLod;

    return Check(Owner.GetDirect3D().CreateSamplerState(&State, &m_State), "a sampler");
}

} // namespace tp::rhi
