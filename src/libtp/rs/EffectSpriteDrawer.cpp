#include "libtp/rs/EffectSpriteDrawer.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "capgras/Log.h"

namespace tp::rs
{

using effect_lib::EffectDrawList;
using effect_lib::EffectRun;
using effect_lib::EffectRunKind;
using effect_lib::EffectVertex;
using eft::ParticleRecord;

/** @brief The two kinds that hide what is behind them. */
static bool WritesDepth(int32_t Blend) noexcept
{
    return Blend == ParticleRecord::Blend_None || Blend == ParticleRecord::Blend_DepthOnly;
}

/** @brief 0x14081D480 (read): the opacity of the picture becomes that of the last sprite. */
static D3D11_RENDER_TARGET_BLEND_DESC GetBlend(int32_t Blend) noexcept
{
    D3D11_RENDER_TARGET_BLEND_DESC Desc = {};
    Desc.BlendEnable = WritesDepth(Blend) ? FALSE : TRUE;
    Desc.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    Desc.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    Desc.BlendOp = D3D11_BLEND_OP_ADD;
    Desc.SrcBlendAlpha = D3D11_BLEND_ONE;
    Desc.DestBlendAlpha = D3D11_BLEND_ZERO;
    Desc.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    Desc.RenderTargetWriteMask = Blend == ParticleRecord::Blend_DepthOnly ? 0 : D3D11_COLOR_WRITE_ENABLE_ALL;

    switch (Blend)
    {
    case ParticleRecord::Blend_Add:
    case ParticleRecord::Blend_Add6:
        Desc.DestBlend = D3D11_BLEND_ONE;
        break;
    case ParticleRecord::Blend_Subtract:
        Desc.BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
        break;
    case ParticleRecord::Blend_Unknown5:
        Desc.SrcBlend = D3D11_BLEND_ONE;
        Desc.DestBlend = D3D11_BLEND_SRC_ALPHA;
        Desc.BlendOp = D3D11_BLEND_OP_SUBTRACT;
        break;
    default:
        break;
    }

    return Desc;
}

static D3D11_COMPARISON_FUNC GetDepthFunction(int32_t DepthTest) noexcept
{
    switch (DepthTest)
    {
    case ParticleRecord::DepthTest_Always:
        return D3D11_COMPARISON_ALWAYS;
    case ParticleRecord::DepthTest_Behind:
        return D3D11_COMPARISON_GREATER;
    default:
        return D3D11_COMPARISON_LESS_EQUAL;
    }
}

bool EffectSpriteDrawer::Initialize(rhi::Device& Device, uint32_t TargetCount)
{
    m_pDevice = &Device;
    m_TargetCount = TargetCount;
    m_Vertices = Device.CreateBuffer(
        { rhi::BufferFlag_Vertex, kMaxQuads * EffectDrawList::kCornerCount * sizeof(EffectVertex), kFramesInFlight });
    m_Constants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(effect_lib::EffectFrameConstants), kFramesInFlight });

    // In 0x14081D480 (read). It makes two more that do not blend the texels, and nobody was seen to choose them.
    for (uint32_t Address = 0; Address < m_Samplers.size(); ++Address)
    {
        rhi::SamplerDesc Desc;
        Desc.m_AddressU = Address; // 0 repeats, 1 mirrors
        Desc.m_AddressV = Address;
        Desc.m_AddressW = Address;
        m_Samplers[Address] = Device.CreateSampler(Desc);
    }

    if (!m_Vertices || !m_Constants || !m_Samplers[0] || !m_Samplers[1])
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_VertexViews[Slot] = Device.CreateVertexBufferView(*m_Vertices, Slot, sizeof(EffectVertex));
        m_ConstantViews[Slot] = Device.CreateConstantBufferView(*m_Constants, Slot);
    }

    return true;
}

rhi::PipelineDesc EffectSpriteDrawer::MakeState(const EffectRunKind& Kind, uint32_t TargetCount)
{
    rhi::PipelineDesc Desc;
    Desc.m_BlendTargetCount = TargetCount;
    std::fill_n(Desc.m_BlendTargets, TargetCount, GetBlend(Kind.m_Blend));
    Desc.m_bDepthTest = true;
    Desc.m_bDepthWrite = WritesDepth(Kind.m_Blend);
    Desc.m_DepthFunction = GetDepthFunction(Kind.m_DepthTest);
    Desc.m_bFrontCounterClockwise = true; // 0x14081E5B0 (read): the shaders 14 to 19 turn the normal by it, and nothing is culled
    Desc.m_Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
    Desc.m_bScissor = true;

    return Desc;
}

const EffectSpriteDrawer::Pipeline& EffectSpriteDrawer::FindPipeline(const EffectRunKind& Kind)
{
    static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, m_Color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EffectVertex, m_Texture), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EffectVertex, m_Detail), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EffectVertex, m_Tangent), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, m_Middle), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    const auto [Place, bIsNew] = m_Pipelines.try_emplace({ Kind.m_Shader, Kind.m_Blend, Kind.m_DepthTest });
    Pipeline& Found = Place->second;

    if (!bIsNew)
    {
        return Found;
    }

    const auto Program = effect_lib::BuildEffectProgram(*m_pDevice, static_cast<effect_lib::EffectShader>(Kind.m_Shader));

    if (!Program.IsComplete())
    {
        capgras::Log("The effects' shader %u could not be built", Kind.m_Shader);
        return Found;
    }

    rhi::PipelineDesc Desc = MakeState(Kind, m_TargetCount);
    Desc.m_VertexShader = Program.m_Vertex;
    Desc.m_GeometryShader = Program.m_Geometry;
    Desc.m_PixelShader = Program.m_Pixel;
    Desc.m_InputElements = kElements;
    Found.m_State = m_pDevice->CreatePipelineState(Desc);

    if (Found.m_State)
    {
        Found.m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*Found.m_State));
    }

    return Found;
}

void EffectSpriteDrawer::UpdateConstants(const Frame& Sources, uint32_t FrameSlot)
{
    static constexpr float kSoftDistance = 0.5f; // 0x1410E4AA0, metres

    // A band in front of a surface: how fast it comes with the distance, which is a part of the far one, and how fast it goes again.
    static constexpr float kBandFactor = 100000.0f;  // 0x1412FE36C
    static constexpr float kBandEndFactor = 2500.0f; // 0x1412FE370

    effect_lib::EffectFrameConstants Constants = {};
    memcpy(Constants.m_Projection, Sources.m_ViewProjection.m_Rows, sizeof(Constants.m_Projection));
    Constants.m_FogFar = Sources.m_FadeEnd;
    Constants.m_FogDistanceRev = 1.0f / (Sources.m_FadeEnd - Sources.m_FadeStart);
    Constants.m_ZAlphaDepth = Sources.m_Far / kSoftDistance;
    Constants.m_ZAlphaRevStart = kBandFactor;
    Constants.m_ZAlphaRevEnd = kBandEndFactor;
    Constants.m_ZFar = Sources.m_Far;
    std::fill(std::begin(Constants.m_ScreenSize), std::end(Constants.m_ScreenSize), 1.0f);
    std::copy(std::begin(Sources.m_Resolution.m_Downscale), std::end(Sources.m_Resolution.m_Downscale), Constants.m_DynamicResolutionScale);

    memcpy(m_Constants->GetMemory(FrameSlot), &Constants, sizeof(Constants));
}

void EffectSpriteDrawer::DrawList(rhi::CommandList& Commands, const EffectDrawList& List, uint32_t FirstQuad, const Frame& Sources,
                                  const Binder& Bind, uint32_t FrameSlot)
{
    static constexpr const char* kTextureNames[EffectRunKind::kMaxTextures] = { "texData0", "texData1", "texData2", "texData3" };

    for (const EffectRun& Run : List.GetRuns())
    {
        const uint32_t First = FirstQuad + Run.m_FirstQuad;

        if (First >= kMaxQuads)
        {
            return;
        }

        const Pipeline& Program = FindPipeline(Run.m_Kind);
        const uint32_t TextureCount = effect_lib::GetTexturesPerSet(Run.m_Kind.m_Shader);
        std::array<rhi::RefPtr<rhi::TextureView>, EffectRunKind::kMaxTextures> Textures;

        for (uint32_t Index = 0; Index < TextureCount; ++Index)
        {
            Textures[Index] = Sources.m_pTextures->Find(Run.m_Kind.m_pFile, Run.m_Kind.m_Textures[Index]);
        }

        const bool bHasAll = std::all_of(Textures.begin(), Textures.begin() + TextureCount, [](const auto& Next) { return !!Next; });

        if (!Program.m_State || !bHasAll)
        {
            continue;
        }

        const rhi::RefPtr<rhi::Sampler>& Sampler = m_Samplers[Run.m_Kind.m_bMirrorsTexture ? 1 : 0];
        const auto Set = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(Program.m_Layout));
        Set->SetConstants("cbChangesEveryFrame", m_ConstantViews[FrameSlot]);

        for (uint32_t Index = 0; Index < TextureCount; ++Index)
        {
            Set->SetTexture(kTextureNames[Index], Textures[Index], Sampler);
        }

        Bind(*Set, Run.m_Kind);
        Commands.SetPipelineState(*Program.m_State);
        Commands.SetDescriptorSet(*Set);
        Commands.SetVertexBuffer(*m_VertexViews[FrameSlot]);
        Commands.Draw(std::min(Run.m_QuadCount, kMaxQuads - First) * EffectDrawList::kCornerCount, 1, First * EffectDrawList::kCornerCount);
    }
}

void EffectSpriteDrawer::Record(rhi::CommandList& Commands, std::span<const EffectDrawList* const> Lists, const rhi::DrawLump& Target,
                                const Frame& Sources, const Binder& Bind, uint32_t FrameSlot)
{
    static constexpr size_t kMaxCorners = size_t{ kMaxQuads } * EffectDrawList::kCornerCount;

    auto* const Corners = static_cast<EffectVertex*>(static_cast<void*>(m_Vertices->GetMemory(FrameSlot)));
    size_t CornerCount = 0;

    for (const EffectDrawList* const List : Lists)
    {
        const std::span<const EffectVertex> Vertices = List->GetVertices();
        const size_t Count = std::min(Vertices.size(), kMaxCorners - CornerCount);
        std::copy_n(Vertices.begin(), Count, Corners + CornerCount);
        CornerCount += Count;
    }

    if (CornerCount == 0 || Sources.m_pTextures == nullptr)
    {
        return;
    }

    UpdateConstants(Sources, FrameSlot);
    Commands.BeginRenderPass(Target);
    Commands.SetViewports({ &Sources.m_Viewport, 1 });
    Commands.SetScissorRects({ &Sources.m_Scissor, 1 });

    uint32_t FirstQuad = 0;

    for (const EffectDrawList* const List : Lists)
    {
        DrawList(Commands, *List, FirstQuad, Sources, Bind, FrameSlot);
        FirstQuad += static_cast<uint32_t>(List->GetVertices().size() / EffectDrawList::kCornerCount);
    }

    Commands.EndRenderPass();
}

} // namespace tp::rs
