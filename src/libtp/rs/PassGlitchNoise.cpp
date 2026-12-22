#include "libtp/rs/PassGlitchNoise.h"

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

bool PassGlitchNoise::Initialize(gx::PfxSystem& Effects)
{
    return Effects.CreateProgram(m_Copy, "copy_buffer_p.shbin") && m_Glitch.Initialize(Effects);
}

bool PassGlitchNoise::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(41); // R10G10B10A2_UNORM, that of the picture

    return m_CopyTarget.Initialize(Device, "CopyForGlitch", kFormat, Width, Height);
}

void PassGlitchNoise::Record(rhi::CommandList& Commands, const gx::PfxSystem& Effects, const gx::PictureTarget& Picture, float Seconds,
                             float DeltaSeconds, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    if (Effects.GetSettings().m_Glitch.m_bEnabled == 0)
    {
        return;
    }

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
    Set->SetTexture("texSrc", Picture.m_View, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"CopyForGlitch");
    Effects.Draw(Commands, m_CopyTarget, m_Copy, *Set);
    Commands.EndEvent();

    m_Glitch.Execute(Effects, Commands, m_CopyTarget, Picture, Seconds, DeltaSeconds, FrameSlot);
}

} // namespace tp::rs
