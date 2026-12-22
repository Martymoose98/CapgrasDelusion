#include "libtp/rs/PassSSAOComposite.h"

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

bool PassSSAOComposite::Initialize(rhi::Device& Device, const gx::PfxSystem& Effects)
{
    return Effects.CreateProgram(m_Program, "pfx_ssao_composite_p.shbin", rhi::BlendMode::Multiply) && m_Triangle.Initialize(Device);
}

void PassSSAOComposite::Record(rhi::CommandList& Commands, const rhi::RefPtr<rhi::TextureView>& Mask,
                               const rhi::RefPtr<rhi::ConstantBufferView>& Resolution, const rhi::DrawLump& Light, uint32_t Width,
                               uint32_t Height) const
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("ssaoTex", Mask, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbDynamicResolution", Resolution);

    Commands.BeginEvent(L"SSAOComposite");
    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height));
    m_Program.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
