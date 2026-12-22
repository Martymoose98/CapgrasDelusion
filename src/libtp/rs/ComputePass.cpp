#include "libtp/rs/ComputePass.h"

#include "capgras/Log.h"
#include "libtp/gx/ResShader.h"

namespace tp::rs
{

bool ComputeProgram::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const char* FileName)
{
    auto* File = dynamic_cast<gx::ResShader*>(Shaders.Find(fnd::HashTextPtr(FileName)));
    m_State = File != nullptr && File->GetShader() ? Device.CreatePipelineState(File->GetShader()) : rhi::RefPtr<rhi::PipelineState>();

    if (!m_State)
    {
        capgras::Log("%s: no shader %s", Shaders.GetName().GetText(), FileName);
        return false;
    }

    m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*m_State));

    return true;
}

rhi::RefPtr<rhi::DescriptorSet> ComputeProgram::CreateSet(void) const
{
    return rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(m_Layout));
}

void ComputeProgram::Dispatch(rhi::CommandList& Commands, const rhi::DescriptorSet& Set, uint32_t Width, uint32_t Height) const
{
    Commands.SetPipelineState(*m_State);
    Commands.SetDescriptorSet(Set);
    Commands.Dispatch((Width + kGroupSize - 1) / kGroupSize, (Height + kGroupSize - 1) / kGroupSize, 1);
    Commands.ResetDescriptorSet(Set);
}

bool ComputeTarget::Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height)
{
    rhi::TextureDesc Desc;
    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_UnorderedAccess | rhi::TextureFlag_RenderTarget;
    Desc.m_Width = Width;
    Desc.m_Height = Height;
    Desc.m_Format = Format;
    const rhi::RefPtr<rhi::Texture> Target = Device.CreateTexture(Name, Desc);

    if (!Target)
    {
        return false;
    }

    m_Output = Device.CreateUnorderedAccessView(*Target);
    m_Target = Device.CreateRenderTargetView(*Target);
    m_View = Device.CreateTextureView(*Target);

    return m_Output && m_Target && m_View;
}

} // namespace tp::rs
