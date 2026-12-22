#include "libtp/rs/PassEffectParticle.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using effect_lib::EffectDrawList;
using effect_lib::EffectRun;
using effect_lib::EffectRunKind;
using effect_lib::EffectVertex;
using eft::ParticleRecord;

/** @brief 0x14081D480 (read): the opacity of the picture becomes that of the last sprite. */
static D3D11_RENDER_TARGET_BLEND_DESC GetBlend(int32_t Blend) noexcept
{
    D3D11_RENDER_TARGET_BLEND_DESC Desc = {};
    Desc.BlendEnable = TRUE;
    Desc.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    Desc.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    Desc.BlendOp = D3D11_BLEND_OP_ADD;
    Desc.SrcBlendAlpha = D3D11_BLEND_ONE;
    Desc.DestBlendAlpha = D3D11_BLEND_ZERO;
    Desc.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    Desc.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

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

bool PassEffectParticle::Initialize(rhi::Device& Device)
{
    m_pDevice = &Device;
    m_Vertices = Device.CreateBuffer(
        { rhi::BufferFlag_Vertex, kMaxQuads * EffectDrawList::kCornerCount * sizeof(EffectVertex), kFramesInFlight });
    m_Constants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(effect_lib::EffectFrameConstants), kFramesInFlight });

    if (!m_Vertices || !m_Constants || !m_SunLight.Initialize(Device) || !m_OtherLight.Initialize(Device) || !m_NoShadow.Initialize(Device))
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

const PassEffectParticle::Pipeline& PassEffectParticle::FindPipeline(const EffectRunKind& Kind)
{
    static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EffectVertex, m_Color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EffectVertex, m_Texture), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EffectVertex, m_Detail), D3D11_INPUT_PER_VERTEX_DATA, 0 },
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

    rhi::PipelineDesc Desc;
    Desc.m_VertexShader = Program.m_Vertex;
    Desc.m_GeometryShader = Program.m_Geometry;
    Desc.m_PixelShader = Program.m_Pixel;
    Desc.m_InputElements = kElements;
    Desc.m_BlendTargetCount = 1;
    Desc.m_BlendTargets[0] = GetBlend(Kind.m_Blend);
    Desc.m_bDepthTest = true;
    Desc.m_DepthFunction = GetDepthFunction(Kind.m_DepthTest);
    Desc.m_Topology = D3D11_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
    Desc.m_bScissor = true;
    Found.m_State = m_pDevice->CreatePipelineState(Desc);

    if (Found.m_State)
    {
        Found.m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*Found.m_State));
    }

    return Found;
}

void PassEffectParticle::UpdateConstants(const Inputs& Sources, uint32_t FrameSlot)
{
    static constexpr float kSoftDistance = 0.5f; // 0x1410E4AA0, metres

    effect_lib::EffectFrameConstants Constants = {};
    memcpy(Constants.m_Projection, Sources.m_ViewProjection.m_Rows, sizeof(Constants.m_Projection));
    Constants.m_FogFar = Sources.m_FadeEnd;
    Constants.m_FogDistanceRev = 1.0f / (Sources.m_FadeEnd - Sources.m_FadeStart);
    Constants.m_ZAlphaDepth = Sources.m_Far / kSoftDistance;
    Constants.m_ZFar = Sources.m_Far;
    std::fill(std::begin(Constants.m_ScreenSize), std::end(Constants.m_ScreenSize), 1.0f);
    std::copy(std::begin(Sources.m_Resolution.m_Downscale), std::end(Sources.m_Resolution.m_Downscale), Constants.m_DynamicResolutionScale);

    memcpy(m_Constants->GetMemory(FrameSlot), &Constants, sizeof(Constants));
}

void PassEffectParticle::SetLight(rhi::DescriptorSet& Set, const Inputs& Sources, uint32_t FrameSlot) const
{
    using effect_lib::EffectHarmonicConstants;
    using effect_lib::EffectHarmonics;
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;
    static constexpr const char* kShadowNames[] = { "texShadow0", "texShadow1", "texShadow2", "texShadow3" };

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const effect_lib::EffectLighting& Light = Sources.m_Lighting;
    const EffectHarmonics Sun = EffectHarmonics::MakeDirectional(Light.m_SunWay * -1.0f, Light.m_SunColor);

    Set.SetConstants("cbChangesEveryEffect", m_SunLight.Write(FrameSlot, EffectHarmonicConstants::Make(Sun, Sources.m_Exposure)));
    Set.SetConstants("cbShadowShLightHandle",
                     m_OtherLight.Write(FrameSlot, EffectHarmonicConstants::Make(Light.m_Ambient, Sources.m_Exposure)));
    Set.SetConstants("SystemCbScene", Sources.m_Scene);
    Set.SetConstants("CbShadow", Sources.m_Shadow.m_Constants ? Sources.m_Shadow.m_Constants : m_NoShadow.Write(FrameSlot, {}));
    Set.SetConstants("CbShadowVolumeTexture", Sources.m_ShadowVolumeConstants);
    Set.SetTexture("texShadowVolume", Sources.m_ShadowVolume, Central.GetSampler(PassSampler::LinearClamp));

    for (size_t Cascade = 0; Cascade < std::size(kShadowNames); ++Cascade)
    {
        Set.SetTexture(kShadowNames[Cascade], Sources.m_Shadow.m_Maps[Cascade], Central.GetSampler(PassSampler::ReverseShadow));
    }
}

void PassEffectParticle::Record(rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    if (Sources.m_pSprites == nullptr || Sources.m_pTextures == nullptr || Sources.m_pSprites->GetRuns().empty())
    {
        return;
    }

    const std::span<const EffectVertex> Vertices = Sources.m_pSprites->GetVertices();
    const size_t Count = std::min<size_t>(Vertices.size(), kMaxQuads * EffectDrawList::kCornerCount);
    memcpy(m_Vertices->GetMemory(FrameSlot), Vertices.data(), Count * sizeof(EffectVertex));
    UpdateConstants(Sources, FrameSlot);

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();

    Commands.BeginEvent(L"Effect Particle");
    Commands.BeginRenderPass(*Sources.m_pTarget);
    Commands.SetViewports({ &Sources.m_Viewport, 1 });
    Commands.SetScissorRects({ &Sources.m_Scissor, 1 });

    for (const EffectRun& Run : Sources.m_pSprites->GetRuns())
    {
        const Pipeline& Program = FindPipeline(Run.m_Kind);
        const rhi::RefPtr<rhi::TextureView> Texture = Sources.m_pTextures->Find(Run.m_Kind.m_pFile, Run.m_Kind.m_Texture);

        if (!Program.m_State || !Texture || Run.m_FirstQuad >= kMaxQuads)
        {
            continue;
        }

        const PassSampler Sampler = Run.m_Kind.m_bClampsTexture ? PassSampler::LinearClamp : PassSampler::LinearWrap;
        const auto Set = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(Program.m_Layout));
        Set->SetConstants("cbChangesEveryFrame", m_ConstantViews[FrameSlot]);
        Set->SetTexture("texData0", Texture, Central.GetSampler(Sampler));

        const bool bBends = Run.m_Kind.m_Shader == static_cast<uint32_t>(effect_lib::EffectShader::Distortion);
        const rhi::RefPtr<rhi::Sampler>& DepthSampler = Central.GetSampler(PassSampler::PointClamp);
        Set->SetTexture(bBends ? "texData1" : "texData2", Sources.m_LinearDepth, DepthSampler);

        if (bBends)
        {
            Set->SetTexture("texData2", Sources.m_Picture, Central.GetSampler(PassSampler::LinearClamp));
        }

        if (Run.m_Kind.m_Shader == static_cast<uint32_t>(effect_lib::EffectShader::Lit))
        {
            SetLight(*Set, Sources, FrameSlot);
        }

        Commands.SetPipelineState(*Program.m_State);
        Commands.SetDescriptorSet(*Set);
        Commands.SetVertexBuffer(*m_VertexViews[FrameSlot]);

        const uint32_t QuadCount = std::min(Run.m_QuadCount, kMaxQuads - Run.m_FirstQuad);
        Commands.Draw(QuadCount * EffectDrawList::kCornerCount, 1, Run.m_FirstQuad * EffectDrawList::kCornerCount);
    }

    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
