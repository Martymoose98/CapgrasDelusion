#include "libtp/rs/PassSsrComposite.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/KeptShare.h"
#include "libtp/gx/PictureTarget.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

/** @brief A size as the shaders take it: with one through it behind. */
static void WriteSize(float (&Target)[4], uint32_t Width, uint32_t Height)
{
    Target[0] = static_cast<float>(Width);
    Target[1] = static_cast<float>(Height);
    Target[2] = 1.0f / Target[0];
    Target[3] = 1.0f / Target[1];
}

bool PassSsrComposite::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders)
{
    // That the light is added is inferred: retail's blend state is made at its start, 0x145225160.
    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(Shaders, "rs_quad_vv.shbin");
    State.m_Blend = rhi::BlendMode::Add;

    return State.m_VertexShader && m_Resolve.Initialize(Device, ResidentShaders, "ssr_ray_resolve_c.shbin") &&
           m_Blurs[0].Initialize(Device, ResidentShaders, "ssr_cross_bilateral_blur_h_c.shbin") &&
           m_Blurs[1].Initialize(Device, ResidentShaders, "ssr_cross_bilateral_blur_v_c.shbin") &&
           m_Composite.Initialize(Device, ResidentShaders, "ssr_composite_p.shbin", State) && m_Triangle.Initialize(Device) &&
           m_ResolveConstants.Initialize(Device) && m_BlurConstants.Initialize(Device) && m_CompositeConstants.Initialize(Device);
}

bool PassSsrComposite::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    const uint32_t HalfWidth = std::max(Width / 2, 1u);
    const uint32_t HalfHeight = std::max(Height / 2, 1u);
    bool IsComplete = m_Between.Initialize(Device, "SsrBetween", gx::kPictureFormat, HalfWidth, HalfHeight);

    for (uint32_t Index = 0; Index < kHistoryCount; ++Index)
    {
        ComputeTarget& Target = m_Reflections[Index];
        IsComplete = IsComplete && Target.Initialize(Device, "SsrReflections", gx::kPictureFormat, HalfWidth, HalfHeight);
        m_ReflectionLumps[Index] = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &Target.m_Target, 1 }));
    }

    m_Width = Width;
    m_Height = Height;
    m_bHasHistory = false;

    return IsComplete;
}

void PassSsrComposite::Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, const gx::SsrSetting& Setting,
                              uint32_t FrameSlot)
{
    static constexpr float kNothing[4] = {};

    const SystemCbScene& Scene = *Sources.m_pScene;
    const uint32_t HalfWidth = std::max(m_Width / 2, 1u);
    const uint32_t HalfHeight = std::max(m_Height / 2, 1u);
    const uint32_t Last = m_Current;
    m_Current = (m_Current + 1) % kHistoryCount;
    const ComputeTarget& Result = m_Reflections[m_Current];
    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);

    if (!m_bHasHistory)
    {
        Commands.ClearTarget(*m_ReflectionLumps[Last], kNothing);
        m_bHasHistory = true;
    }

    CbSsrRayResolveParam Resolve;
    Resolve.m_InverseView = Scene.m_InverseView.Expand();
    Resolve.m_PreviousViewProjection = Scene.m_PreviousViewProjection;
    std::copy_n(Scene.m_UvToView, std::size(Scene.m_UvToView), Resolve.m_UvToView);
    WriteSize(Resolve.m_OutSize, HalfWidth, HalfHeight);
    WriteSize(Resolve.m_InSize, m_Width, m_Height);
    Resolve.m_FarClip = Scene.m_FarClip;
    Resolve.m_NearClip = Scene.m_NearClip;
    Resolve.m_TemporalRate = gx::GetKeptShare(Setting.m_TemporalRate, Scene.m_DeltaTime);

    Commands.BeginEvent(L"SsrRayResolve");
    const rhi::RefPtr<rhi::DescriptorSet> ResolveSet = m_Resolve.CreateSet();
    ResolveSet->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    ResolveSet->SetConstants("CbSsrRayResolveParam", m_ResolveConstants.Write(FrameSlot, Resolve));
    ResolveSet->SetTexture("ssrRayMap", Sources.m_Rays);
    ResolveSet->SetTexture("ssrPrevMap", m_Reflections[Last].m_View, Sampler);
    ResolveSet->SetTexture("sceneMap", Sources.m_Light);
    ResolveSet->SetOutput("outSsrMap", Result.m_Output);
    m_Resolve.Dispatch(Commands, *ResolveSet, HalfWidth, HalfHeight);
    Commands.EndEvent();

    // The blurred picture is also what the next frame mixes its own with.
    CbSsrBlur Blur;
    WriteSize(Blur.m_Size, HalfWidth, HalfHeight);
    Blur.m_Sharpness = Setting.m_Sharpness;
    const rhi::RefPtr<rhi::ConstantBufferView>& BlurView = m_BlurConstants.Write(FrameSlot, Blur);
    const ComputeTarget* From = &Result;
    const ComputeTarget* Into = &m_Between;

    Commands.BeginEvent(L"SsrRayBilateral");

    for (const ComputeProgram& Program : m_Blurs)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetConstants("cbBlurParam", BlurView);
        Set->SetTexture("ssrRayMap", Sources.m_Rays);
        Set->SetTexture("srcMap", From->m_View);
        Set->SetOutput("outMap", Into->m_Output);
        Program.Dispatch(Commands, *Set, HalfWidth, HalfHeight);
        std::swap(From, Into);
    }

    Commands.EndEvent();

    CbSsrCompositeParam Composite;
    Composite.m_View = Scene.m_View.Expand();
    std::copy_n(Scene.m_UvToView, std::size(Scene.m_UvToView), Composite.m_UvToView);
    Composite.m_FarClip = Scene.m_FarClip;
    Composite.m_NearClip = Scene.m_NearClip;
    Composite.m_Intensity = Setting.m_Intensity;

    Commands.BeginEvent(L"SsrComposite");
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Composite.CreateSet();
    Set->SetConstants("CbSsrCompositeParam", m_CompositeConstants.Write(FrameSlot, Composite));
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("ssrMap", Result.m_View, Sampler);
    Set->SetTexture("ssrRayMap", Sources.m_Rays, Sampler);
    Set->SetTexture("texGBuffer0", Sources.m_BaseColor, Sampler);
    Set->SetTexture("texGBuffer1", Sources.m_Surface, Sampler);
    Set->SetTexture("texGBuffer3", Sources.m_Normal, Sampler);
    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Sources.m_Size.m_Width), static_cast<float>(Sources.m_Size.m_Height));
    m_Composite.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
