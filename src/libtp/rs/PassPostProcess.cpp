#include "libtp/rs/PassPostProcess.h"

namespace tp::rs
{

bool PassPostProcess::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(41); // R10G10B10A2_UNORM, 0x1407ED38C (read)

    return m_Target.Initialize(Device, "PostProcess", kFormat, Width, Height);
}

void PassPostProcess::Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const Inputs& Sources, uint32_t FrameSlot)
{
    const auto MakeInput = [this](const rhi::RefPtr<rhi::TextureView>& View)
    { return gx::PictureTarget{ View, {}, m_Target.m_Width, m_Target.m_Height }; };

    gx::PfxSystem::Inputs Pictures;
    Pictures.m_Color = MakeInput(Sources.m_Light);
    Pictures.m_Depth = MakeInput(Sources.m_Depth);
    Pictures.m_LinearDepth = MakeInput(Sources.m_LinearDepth);
    Pictures.m_MeasuredColor = Sources.m_MeasuredLight;
    Pictures.m_Resolution = Sources.m_Resolution;
    Pictures.m_ResolutionScale = Sources.m_ResolutionScale;
    Pictures.m_DeltaSeconds = Sources.m_pScene->m_DeltaTime;
    Pictures.m_NearClip = Sources.m_pScene->m_NearClip;
    Pictures.m_FarClip = Sources.m_pScene->m_FarClip;

    Commands.BeginEvent(L"PostProcess");
    Effects.Render(Commands, Pictures, m_Target, FrameSlot);
    Commands.EndEvent();
}

} // namespace tp::rs
