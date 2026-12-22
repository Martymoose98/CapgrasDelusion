#include "libtp/rs/PassLighting.h"

#include <cstdio>
#include <iterator>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

/** @brief Added to what is there, and only where something was drawn: the triangle lies at the far plane. In 0x1408BAE20 (read). */
static rhi::PipelineDesc MakeState(void) noexcept
{
    rhi::PipelineDesc State;
    State.m_BlendTargetCount = 1;
    State.m_BlendTargets[0] = { TRUE, // 0x14152BB68
                                D3D11_BLEND_SRC_ALPHA,
                                D3D11_BLEND_ONE,
                                D3D11_BLEND_OP_ADD,
                                D3D11_BLEND_SRC_ALPHA,
                                D3D11_BLEND_ONE,
                                D3D11_BLEND_OP_ADD,
                                D3D11_COLOR_WRITE_ENABLE_ALL };
    State.m_CullMode = D3D11_CULL_BACK;
    State.m_bDepthTest = true;
    State.m_DepthFunction = D3D11_COMPARISON_GREATER; // 0x14152BA88
    State.m_bScissor = true;

    return State;
}

bool PassLighting::Initialize(rhi::Device& Device, fnd::SharedHandle<res::ResourcePack> Shaders)
{
    m_pDevice = &Device;
    m_Shaders = std::move(Shaders);

    return m_Triangle.Initialize(Device);
}

uint32_t PassLighting::ChooseVariant(const Inputs& Sources) noexcept
{
    uint32_t Variant = Variant_AddsToTarget;
    Variant |= Sources.m_bHasProbes ? Variant_LightProbes : 0u;
    Variant |= Sources.m_ShadowMask ? Variant_SunShadow : 0u;
    Variant |= Sources.m_bHasSky ? Variant_Sky : 0u;
    Variant |= Sources.m_bHasSun ? Variant_Sun : 0u;

    return Variant;
}

const ScreenProgram* PassLighting::GetProgram(uint32_t Variant)
{
    ScreenProgram& Program = m_Programs[Variant];

    if (!Program.m_State)
    {
        char FileName[32] = {};
        snprintf(FileName, sizeof(FileName), "rs_df_lighting_p.%u.shbin", Variant);

        if (!Program.Initialize(*m_pDevice, *m_Shaders, FileName, MakeState()))
        {
            return nullptr;
        }
    }

    return &Program;
}

void PassLighting::Record(rhi::CommandList& Commands, const rhi::DrawLump& Target, const Inputs& Sources)
{
    static constexpr const char* kGBufferNames[] = { "texGBuffer0", "texGBuffer1", "texGBuffer2", "texGBuffer3", "texGBuffer4" };
    static constexpr const char* kProbeNames[] = { "texProbeCoeffR", "texProbeCoeffG", "texProbeCoeffB" };

    if (!Sources.m_bHasSun && !Sources.m_bHasSky)
    {
        return;
    }

    const ScreenProgram* Program = GetProgram(ChooseVariant(Sources));

    if (Program == nullptr)
    {
        return;
    }

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler>& Usual = Central.GetSampler(PassSampler::LinearWrap);
    const rhi::RefPtr<rhi::Sampler>& Clamped = Central.GetSampler(PassSampler::LinearClamp);
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program->CreateSet();

    for (size_t Index = 0; Index < std::size(kGBufferNames); ++Index)
    {
        Set->SetTexture(kGBufferNames[Index], Sources.m_GBuffer[Index], Usual);
    }

    Set->SetConstants("SystemCbScene", Sources.m_Scene);
    Set->SetConstants("SystemCbLight", Sources.m_Light);
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, Usual);
    Set->SetTexture("texSkinLUT", Sources.m_SkinTable, Clamped);
    Set->SetTexture("texEnvBRDF", Sources.m_EnvironmentBrdf, Clamped);
    Set->SetTexture("texSpecularLD", Sources.m_SkyReflection, Usual);
    Set->SetConstants("SystemCbLocalIbl", Sources.m_LocalReflection);
    Set->SetTexture("texLocalSpecularLD0", Sources.m_LocalReflectionCube, Usual);
    Set->SetConstants("CbShadow", Sources.m_Shadow);
    Set->SetTexture("texShadowBlur", Sources.m_ShadowMask, Usual);

    Set->SetConstants("SystemCbLightProbe", Sources.m_LightProbe);
    Set->SetTexture("texProbeIndirection", Sources.m_ProbeIndirection, Central.GetSampler(PassSampler::PointClamp));

    for (size_t Index = 0; Index < std::size(kProbeNames); ++Index)
    {
        Set->SetTexture(kProbeNames[Index], Sources.m_ProbeCoefficients[Index], Clamped);
    }

    Commands.BeginEvent(L"Lighting");
    Commands.BeginRenderPass(Target);
    Commands.BeginEvent(L"Deferred Light Pass");
    Program->Draw(Commands, *Set, m_Triangle);
    Commands.EndEvent();
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
