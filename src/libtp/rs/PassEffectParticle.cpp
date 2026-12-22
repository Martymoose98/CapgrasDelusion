#include "libtp/rs/PassEffectParticle.h"

#include <iterator>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

bool PassEffectParticle::Initialize(rhi::Device& Device)
{
    return m_Drawer.Initialize(Device, 1) && m_SunLight.Initialize(Device) && m_OtherLight.Initialize(Device) &&
           m_NoShadow.Initialize(Device);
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
    using effect_lib::EffectShader;
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    const auto Bind = [&](rhi::DescriptorSet& Set, const effect_lib::EffectRunKind& Kind)
    {
        const gx::GxCentral& Central = gx::GxCentral::GetInstance();
        const bool bBends = Kind.m_Shader == static_cast<uint32_t>(EffectShader::Distortion);
        Set.SetTexture(bBends ? "texData1" : "texData2", Sources.m_LinearDepth, Central.GetSampler(PassSampler::PointClamp));

        if (bBends)
        {
            Set.SetTexture("texData2", Sources.m_Picture, Central.GetSampler(PassSampler::LinearClamp));
        }

        if (Kind.m_Shader == static_cast<uint32_t>(EffectShader::Lit))
        {
            SetLight(Set, Sources, FrameSlot);
        }
    };

    Commands.BeginEvent(L"Effect Particle");
    m_Drawer.Record(Commands, Sources.m_Lists, *Sources.m_pTarget, Sources.m_Frame, Bind, FrameSlot);
    Commands.EndEvent();
}

} // namespace tp::rs
