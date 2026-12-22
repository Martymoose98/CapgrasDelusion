#include "libtp/rhi/Resources.h"

#include <algorithm>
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
    const DXGI_FORMAT DxgiFormat = GetDxgiFormat(Desc.m_Format);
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
    else
    {
        capgras::NotBuilt(0x14079E400, "1D textures");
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

        const SubresourceLayout& Layout = m_Layouts[Index];
        const size_t RowSize = std::min<size_t>(static_cast<size_t>(Layout.m_RowPitch), Mapped.RowPitch);

        for (uint32_t Slice = 0; Slice < Layout.m_Depth; ++Slice)
        {
            const uint8_t* Source = m_Memory.data() + Layout.m_Offset + Layout.m_SlicePitch * Slice;
            uint8_t* Target = static_cast<uint8_t*>(Mapped.pData) + size_t{ Mapped.DepthPitch } * Slice;

            for (uint32_t Row = 0; Row < Layout.m_RowCount; ++Row)
            {
                memcpy(Target, Source, RowSize);
                Source += Layout.m_RowPitch;
                Target += Mapped.RowPitch;
            }
        }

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

// ---- Views ---------------------------------------------------------------------------------------------------------

bool TextureView::Initialize(Device& Owner, Texture& Source)
{
    const TextureDesc& Desc = Source.GetDesc();

    D3D11_SHADER_RESOURCE_VIEW_DESC View = {};
    View.Format = GetDxgiFormat(Desc.m_Format);

    if (Desc.m_Type == TextureType::Texture2D && Desc.m_SampleCount > 1)
    {
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
    }
    else if (Desc.m_Type == TextureType::Texture2D && Desc.m_DepthOrArraySize == 1)
    {
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        View.Texture2D.MipLevels = Desc.m_MipCount;
    }
    else if (Desc.m_Type == TextureType::Texture2D)
    {
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        View.Texture2DArray.MipLevels = Desc.m_MipCount;
        View.Texture2DArray.ArraySize = Desc.m_DepthOrArraySize;
    }
    else if (Desc.m_Type == TextureType::Cube)
    {
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
        View.TextureCube.MipLevels = Desc.m_MipCount;
    }
    else
    {
        View.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
        View.Texture3D.MipLevels = Desc.m_MipCount;
    }

    if (!Check(Owner.GetDirect3D().CreateShaderResourceView(Source.GetResource(), &View, &m_View), "a texture view"))
    {
        return false;
    }

    Source.AddRef();
    m_Texture = RefPtr<Texture>::Adopt(&Source);

    return true;
}

bool RenderTargetView::Initialize(Device& Owner, Texture& Target, Format ViewFormat)
{
    D3D11_RENDER_TARGET_VIEW_DESC View = {};
    View.Format = GetDxgiFormat(ViewFormat == Format::Unknown ? Target.GetDesc().m_Format : ViewFormat);
    View.ViewDimension = Target.GetDesc().m_SampleCount > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;

    if (!Check(Owner.GetDirect3D().CreateRenderTargetView(Target.GetResource(), &View, &m_View), "a render target view"))
    {
        return false;
    }

    Target.AddRef();
    m_Texture = RefPtr<Texture>::Adopt(&Target);

    return true;
}

bool DepthStencilView::Initialize(Device& Owner, Texture& Target)
{
    D3D11_DEPTH_STENCIL_VIEW_DESC View = {};
    View.Format = GetDxgiFormat(Target.GetDesc().m_Format);
    View.ViewDimension = Target.GetDesc().m_SampleCount > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;

    if (!Check(Owner.GetDirect3D().CreateDepthStencilView(Target.GetResource(), &View, &m_View), "a depth view"))
    {
        return false;
    }

    Target.AddRef();
    m_Texture = RefPtr<Texture>::Adopt(&Target);

    return true;
}

// ---- Buffer --------------------------------------------------------------------------------------------------------

bool Buffer::Initialize(Device& Owner, const BufferDesc& Desc)
{
    static constexpr UINT kBindFlags[] = { D3D11_BIND_CONSTANT_BUFFER, D3D11_BIND_VERTEX_BUFFER, D3D11_BIND_INDEX_BUFFER };

    const bool IsFixed = Desc.m_pInitialData != nullptr;
    const CD3D11_BUFFER_DESC Direct3DDesc(Desc.m_Size, kBindFlags[static_cast<uint32_t>(Desc.m_Kind)],
                                          IsFixed ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DYNAMIC, IsFixed ? 0 : D3D11_CPU_ACCESS_WRITE);
    const D3D11_SUBRESOURCE_DATA Initial = { Desc.m_pInitialData, 0, 0 };

    m_Size = Desc.m_Size;
    m_Memory.assign(IsFixed ? 0 : size_t{ Desc.m_Size } * Desc.m_VersionCount, 0);

    return Check(Owner.GetDirect3D().CreateBuffer(&Direct3DDesc, IsFixed ? &Initial : nullptr, &m_Buffer), "a buffer");
}

void Buffer::FlushVersion(ID3D11DeviceContext& Context, uint32_t Version)
{
    if (m_Memory.empty())
    {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE Mapped = {};

    if (Check(Context.Map(m_Buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped), "to map a buffer"))
    {
        memcpy(Mapped.pData, GetMemory(Version), m_Size);
        Context.Unmap(m_Buffer.Get(), 0);
    }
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
    static constexpr D3D11_COMPARISON_FUNC kCompareFunctions[] = { // 0x140CD6040 and 0x140CD6060
        D3D11_COMPARISON_NEVER,      D3D11_COMPARISON_EQUAL,   D3D11_COMPARISON_NOT_EQUAL,     D3D11_COMPARISON_LESS,
        D3D11_COMPARISON_LESS_EQUAL, D3D11_COMPARISON_GREATER, D3D11_COMPARISON_GREATER_EQUAL, D3D11_COMPARISON_ALWAYS,
    };
    static constexpr D3D11_TEXTURE_ADDRESS_MODE kAddressModes[] = { // 0x140CD6050
        D3D11_TEXTURE_ADDRESS_WRAP,   D3D11_TEXTURE_ADDRESS_MIRROR,      D3D11_TEXTURE_ADDRESS_CLAMP,
        D3D11_TEXTURE_ADDRESS_BORDER, D3D11_TEXTURE_ADDRESS_MIRROR_ONCE,
    };
    static constexpr float kBorderColors[][4] = { { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f } };

    const auto GetFilter = [](uint32_t IsLinear) { return IsLinear != 0 ? D3D11_FILTER_TYPE_LINEAR : D3D11_FILTER_TYPE_POINT; };
    const D3D11_FILTER_REDUCTION_TYPE Reduction = Desc.m_bCompare ? D3D11_FILTER_REDUCTION_TYPE_COMPARISON
                                                                  : D3D11_FILTER_REDUCTION_TYPE_STANDARD;

    D3D11_SAMPLER_DESC State = {};
    State.Filter = Desc.m_MaxAnisotropy != 0
                       ? D3D11_ENCODE_ANISOTROPIC_FILTER(Reduction)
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

// ---- Shader and pipeline -------------------------------------------------------------------------------------------

bool Shader::Initialize(Device& Owner, StageMask Stage, std::span<const uint8_t> Bytecode)
{
    ID3D11Device& Direct3D = Owner.GetDirect3D();

    if (Stage == StageMask_Vertex)
    {
        m_Bytecode.assign(Bytecode.begin(), Bytecode.end());

        return Check(Direct3D.CreateVertexShader(Bytecode.data(), Bytecode.size(), nullptr, &m_VertexShader), "a vertex shader");
    }

    if (Stage == StageMask_Pixel)
    {
        return Check(Direct3D.CreatePixelShader(Bytecode.data(), Bytecode.size(), nullptr, &m_PixelShader), "a pixel shader");
    }

    capgras::NotBuilt(0x1407A45E0, "geometry, hull, domain and compute shaders");

    return false;
}

/** @brief The UI's modes with retail's factors (read); that its factor 6 is the target's colour is inferred. */
static D3D11_RENDER_TARGET_BLEND_DESC GetBlendDesc(BlendMode Mode)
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
    if (!Desc.m_VertexShader || !Desc.m_PixelShader)
    {
        return false;
    }

    m_VertexShader = Desc.m_VertexShader;
    m_PixelShader = Desc.m_PixelShader;
    m_Topology = Desc.m_Topology;

    D3D11_BLEND_DESC Blend = {};
    Blend.RenderTarget[0] = GetBlendDesc(Desc.m_Blend);

    CD3D11_DEPTH_STENCIL_DESC DepthStencil(D3D11_DEFAULT);
    DepthStencil.DepthEnable = Desc.m_bDepthTest || Desc.m_bDepthWrite;
    DepthStencil.DepthWriteMask = Desc.m_bDepthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    DepthStencil.DepthFunc = Desc.m_bDepthTest ? Desc.m_DepthFunction : D3D11_COMPARISON_ALWAYS;

    CD3D11_RASTERIZER_DESC Rasterizer(D3D11_DEFAULT);
    Rasterizer.CullMode = Desc.m_CullMode;
    Rasterizer.FrontCounterClockwise = Desc.m_bFrontCounterClockwise;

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

// ---- DescriptorSet -------------------------------------------------------------------------------------------------

void DescriptorSet::SetTexture(uint32_t Register, uint32_t Stages, RefPtr<TextureView> View)
{
    m_Elements.push_back({ DescriptorType::ShaderResource, Register, Stages, std::move(View), {}, {} });
}

void DescriptorSet::SetSampler(uint32_t Register, uint32_t Stages, RefPtr<Sampler> State)
{
    m_Elements.push_back({ DescriptorType::Sampler, Register, Stages, {}, std::move(State), {} });
}

void DescriptorSet::SetConstants(uint32_t Register, uint32_t Stages, RefPtr<ConstantBufferView> View)
{
    m_Elements.push_back({ DescriptorType::ConstantBuffer, Register, Stages, {}, {}, std::move(View) });
}

} // namespace tp::rhi
