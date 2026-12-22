#include "libtp/rs/PassShadowBlur.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

/** @brief CbBilateralBlur2D, by the shader's reflection. */
struct SmoothingConstants
{
    float m_TextureSize[4]; // and one over it
    float m_Sharpness;
    float m_Padding14[3];
};

static_assert(sizeof(SmoothingConstants) == 32);

bool PassShadowBlur::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders)
{
    rhi::PipelineDesc State;
    State.m_CullMode = D3D11_CULL_BACK;
    State.m_bScissor = true;

    // Retail's vertex shader is pfx_vv; it differs from ours in the depth alone, which nothing tests here.
    for (size_t Count = 0; Count < m_Projections.size(); ++Count)
    {
        const std::string FileName = "rs_shadow_projection_p." + std::to_string(Count) + ".shbin";

        if (!m_Projections[Count].Initialize(Device, Shaders, FileName.c_str(), State))
        {
            return false;
        }
    }

    m_SmoothingConstants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SmoothingConstants), kFramesInFlight });

    return m_SmoothingConstants && m_Triangle.Initialize(Device) &&
           m_Smoothing.Initialize(Device, ResidentShaders, "bilateral_blur_2d_c.shbin");
}

bool PassShadowBlur::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(18); // in 0x1408C81F0 (read)

    if (!m_Mask.Initialize(Device, "ShadowProjection", kFormat, Width, Height) ||
        !m_Smoothed.Initialize(Device, "ShadowBlurCs", kFormat, Width, Height))
    {
        return false;
    }

    m_MaskLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &m_Mask.m_Target, 1 }));
    m_NoTargets = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}));

    return true;
}

void PassShadowBlur::Record(rhi::CommandList& Commands, rhi::Device& Device, const PassShadow& Shadows, const Inputs& Sources,
                            const ShadowBlurSettings& Wanted, uint32_t FrameSlot)
{
    const float Width = static_cast<float>(Sources.m_Size.m_Width);
    const float Height = static_cast<float>(Sources.m_Size.m_Height);
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, Width, Height, 0.0f, 1.0f };
    const D3D11_RECT Scissor = { 0, 0, static_cast<LONG>(Sources.m_Size.m_Width), static_cast<LONG>(Sources.m_Size.m_Height) };

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const ScreenProgram& Projection = m_Projections[std::min<size_t>(Shadows.GetCascadeCount(), kMaxCascades)];
    const rhi::RefPtr<rhi::DescriptorSet> Set = Projection.CreateSet();
    Set->SetConstants("SystemCbScene", Sources.m_Scene);
    Set->SetConstants("CbShadow", Shadows.GetConstants());
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, Central.GetSampler(PassSampler::LinearWrap));

    for (uint32_t Cascade = 0; Cascade < kMaxCascades; ++Cascade)
    {
        Set->SetTexture(("texShadow" + std::to_string(Cascade)).c_str(), Shadows.GetMap(Cascade),
                        Central.GetSampler(PassSampler::ReverseShadow));
    }

    Commands.BeginEvent(L"ShadowProjection");
    Commands.BeginRenderPass(*m_MaskLump);
    Commands.SetViewports({ &Viewport, 1 });
    Commands.SetScissorRects({ &Scissor, 1 });
    Projection.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();

    m_bIsSmooth = Wanted.m_bIsSmooth;

    if (!m_bIsSmooth)
    {
        return;
    }

    const SmoothingConstants Constants = { { Width, Height, 1.0f / Width, 1.0f / Height }, Wanted.m_Sharpness, {} };
    memcpy(m_SmoothingConstants->GetMemory(FrameSlot), &Constants, sizeof(Constants));

    const rhi::RefPtr<rhi::DescriptorSet> Smooth = m_Smoothing.CreateSet();
    Smooth->SetConstants("CbBilateralBlur2D", Device.CreateConstantBufferView(*m_SmoothingConstants, FrameSlot));
    Smooth->SetTexture("src_texture", m_Mask.m_View);
    Smooth->SetOutput("dst_texture", m_Smoothed.m_Output);

    // The mask has to be free before the compute shader reads it.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();

    Commands.BeginEvent(L"ShadowBlurCs");
    m_Smoothing.Dispatch(Commands, *Smooth, Sources.m_Size.m_Width, Sources.m_Size.m_Height);
    Commands.EndEvent();
}

} // namespace tp::rs
