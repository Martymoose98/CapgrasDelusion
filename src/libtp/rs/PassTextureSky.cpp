#include "libtp/rs/PassTextureSky.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

static constexpr uint32_t kPositionSlot = 0;
static constexpr uint32_t kUvSlot = 1;

/** @brief Each in a buffer of its own. */
static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, kPositionSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R16G16_FLOAT, kUvSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
};

bool PassTextureSky::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const gx::PfxSystem& Effects,
                                rhi::RefPtr<rhi::TextureView> DefaultTexture)
{
    // Seen from inside, at any distance, and behind everything.
    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(Shaders, "rs_sky_vv.shbin");
    State.m_PixelShader = FindShader(Shaders, "rs_sky_sphere_p.shbin");
    State.m_InputElements = kElements;
    State.m_CullMode = D3D11_CULL_NONE;
    State.m_bDepthClip = false;
    State.m_bScissor = true;

    m_State = State.m_VertexShader && State.m_PixelShader ? Device.CreatePipelineState(State) : rhi::RefPtr<rhi::PipelineState>();

    if (!m_State)
    {
        return false;
    }

    m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*m_State));
    m_DefaultTexture = std::move(DefaultTexture);

    return m_Constants.Initialize(Device) && m_Triangle.Initialize(Device) && Effects.CreateProgram(m_CopyProgram, "copy_buffer_p.shbin");
}

bool PassTextureSky::CreateTargets(rhi::Device& Device, const rhi::RefPtr<rhi::RenderTargetView>& Light, uint32_t Width, uint32_t Height)
{
    static constexpr auto kCopyFormat = static_cast<rhi::Format>(13);
    static constexpr uint32_t kCopyDivisor = 4; // a factor of 0.25, 0x140D4F060

    m_Target = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &Light, 1 }));
    m_Viewport = { 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height), 0.0f, 1.0f };

    return m_Copy.Initialize(Device, "CopyForSkyFog", kCopyFormat, std::max(Width / kCopyDivisor, 1u), std::max(Height / kCopyDivisor, 1u));
}

CbSky PassTextureSky::MakeConstants(const SceneSkySphere& Sky, float Ev) noexcept
{
    const float Exposure = GetExposure(Ev);
    const auto Expose = [Exposure](float Value) { return Value * Exposure; };
    const K_MATH::CMatrix World = K_MATH::MakeTransform({}, Sky.m_Rotation, Sky.m_Scale);

    CbSky Result = {};
    std::transform(std::begin(Sky.m_MultipliedColor), std::end(Sky.m_MultipliedColor), Result.m_MulColor, Expose);
    std::transform(std::begin(Sky.m_AddedColor), std::end(Sky.m_AddedColor), Result.m_AddColor, Expose);
    memcpy(Result.m_World, World.m_Rows, sizeof(Result.m_World));

    return Result;
}

void PassTextureSky::Record(rhi::CommandList& Commands, const SceneSkySphere& Sky, const rhi::RefPtr<rhi::ConstantBufferView>& Scene,
                            const rhi::RefPtr<rhi::TextureView>& LightView, float Ev, uint32_t FrameSlot)
{
    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const gx::tpGxMeshHead* Head = Sky.m_pDome != nullptr ? Sky.m_pDome->GetMeshHead() : nullptr;

    if (Head == nullptr)
    {
        return;
    }

    const auto Set = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(m_Layout));
    Set->SetConstants("SystemCbScene", Scene);
    Set->SetConstants("CbSky", m_Constants.Write(FrameSlot, MakeConstants(Sky, Ev)));
    Set->SetTexture("texColor", Sky.m_Texture ? Sky.m_Texture : m_DefaultTexture, Central.GetSampler(PassSampler::LinearWrap));

    Commands.BeginEvent(L"Texture Sky");
    Commands.BeginRenderPass(*m_Target);
    Commands.SetViewports({ &m_Viewport, 1 });
    Commands.SetPipelineState(*m_State);
    Commands.SetDescriptorSet(*Set);

    const std::span<const gx::tpGxMeshHead::Shape> Shapes = Head->GetShapes();

    for (size_t Index = 0; Index < std::min(Shapes.size(), Sky.m_pDome->GetShapes().size()); ++Index)
    {
        const gx::ResMesh::ShapeBuffers& Buffers = Sky.m_pDome->GetShapes()[Index];
        const rhi::VertexBufferView* Positions = Buffers.Find(gx::MeshSemantic::Position);
        const rhi::VertexBufferView* Uvs = Buffers.Find(gx::MeshSemantic::TexCoord);

        if (Positions == nullptr || Uvs == nullptr || !Buffers.m_Indices)
        {
            continue;
        }

        Commands.SetVertexBuffer(*Positions, kPositionSlot);
        Commands.SetVertexBuffer(*Uvs, kUvSlot);
        Commands.SetIndexBuffer(*Buffers.m_Indices);
        Commands.DrawIndexed(Shapes[Index].m_IndexCount);
    }

    Commands.ResetDescriptorSet(*Set);
    Commands.EndRenderPass();
    Commands.EndEvent();

    // The target of the copy takes the place of the light, which is free to be read then.
    const rhi::RefPtr<rhi::DescriptorSet> CopySet = m_CopyProgram.CreateSet();
    CopySet->SetTexture("texSrc", LightView, Central.GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"CopyForSkyTextureFog");
    m_Copy.Begin(Commands);
    m_CopyProgram.Draw(Commands, *CopySet, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
