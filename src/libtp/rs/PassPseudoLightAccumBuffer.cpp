#include "libtp/rs/PassPseudoLightAccumBuffer.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

bool PassPseudoLightAccumBuffer::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders)
{
    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(Shaders, "rs_quad_vv.shbin");

    return State.m_VertexShader && m_Program.Initialize(Device, ResidentShaders, "pseudo_light_accum_buffer_p.shbin", State) &&
           m_Triangle.Initialize(Device) && m_Constants.Initialize(Device);
}

bool PassPseudoLightAccumBuffer::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(13); // R16G16B16A16_FLOAT

    return m_Target.Initialize(Device, "PseudoLightAccum", kFormat, Width / 2, Height / 2);
}

void PassPseudoLightAccumBuffer::Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::LuminanceMeasure& Measure,
                                        float Exposure, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    // The sky's: 0x1407E9074 to 0x1407E90A1 (read).
    CbPseudoLightAccumBuffer Constants;
    Constants.m_PixelLuminanceClampMax = Measure.m_PixelLimit;
    Constants.m_SkyPixelLuminance = Measure.m_SkyEv >= 0.0f ? EvToLuminance(Measure.m_SkyEv) * Exposure : -1.0f;

    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::PointClamp);
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("sceneMap", Sources.m_Light, Sampler);
    Set->SetTexture("depthMap", Sources.m_HalfLinearDepth, Sampler);
    Set->SetTexture("texGBuffer0", Sources.m_BaseColor, Sampler);
    Set->SetTexture("texGBuffer1", Sources.m_Surface, Sampler);
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetConstants("CbPseudoLightAccumBuffer", m_Constants.Write(FrameSlot, Constants));

    Commands.BeginEvent(L"PseudoLightAccum");
    m_Target.Begin(Commands);
    m_Program.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
