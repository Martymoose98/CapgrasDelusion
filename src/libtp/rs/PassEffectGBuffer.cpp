#include "libtp/rs/PassEffectGBuffer.h"

#include <iterator>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

void PassEffectGBuffer::SetProbes(rhi::DescriptorSet& Set, const Inputs& Sources)
{
    static constexpr const char* kProbeNames[] = { "texProbeCoeffR", "texProbeCoeffG", "texProbeCoeffB" };
    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const gx::IndirectLight& Light = *Sources.m_pIndirectLight;

    Set.SetConstants("SystemCbLightProbe", Sources.m_LightProbe);
    Set.SetTexture("texProbeIndirection", Light.m_ProbeIndirection, Central.GetSampler(PassSampler::PointClamp));

    for (size_t Index = 0; Index < std::size(kProbeNames); ++Index)
    {
        Set.SetTexture(kProbeNames[Index], Light.m_ProbeCoefficients[Index], Central.GetSampler(PassSampler::LinearClamp));
    }
}

bool PassEffectGBuffer::Record(rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot)
{
    if (Sources.m_pSprites == nullptr || Sources.m_pSprites->GetRuns().empty())
    {
        return false;
    }

    const auto Bind = [&Sources](rhi::DescriptorSet& Set, const effect_lib::EffectRunKind&)
    {
        Set.SetTexture("texData4", Sources.m_LinearDepth, gx::GxCentral::GetInstance().GetSampler(PassSampler::PointClamp));
        Set.SetConstants("SystemCbScene", Sources.m_Scene);
        SetProbes(Set, Sources);
    };

    Commands.BeginEvent(L"Effect G-Buffer");
    m_Drawer.Record(Commands, { &Sources.m_pSprites, 1 }, *Sources.m_pTarget, Sources.m_Frame, Bind, FrameSlot);
    Commands.EndEvent();

    return true;
}

} // namespace tp::rs
