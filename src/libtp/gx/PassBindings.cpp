#include "libtp/gx/PassBindings.h"

#include "libtp/gx/GxCentral.h"

namespace tp::gx
{

void PassBindings::Clear(void) noexcept
{
    m_Bindings.clear();
}

void PassBindings::AddConstants(const char* Name, rhi::RefPtr<rhi::ConstantBufferView> View, const char* Master)
{
    m_Bindings.push_back({ Name, Master, std::move(View), {}, PassSampler::Default, false });
}

void PassBindings::AddTexture(const char* Name, rhi::RefPtr<rhi::TextureView> View, PassSampler Sampler, const char* Master)
{
    m_Bindings.push_back({ Name, Master, {}, std::move(View), Sampler, true });
}

void PassBindings::Set(rhi::DescriptorSet& Target, const Binding& One) const
{
    if (One.m_bIsTexture)
    {
        Target.SetTexture(One.m_Name.c_str(), One.m_Texture, GxCentral::GetInstance().GetSampler(One.m_Sampler));
    }
    else
    {
        Target.SetConstants(One.m_Name.c_str(), One.m_Constants);
    }
}

void PassBindings::Apply(rhi::DescriptorSet& Target, const char* Master) const
{
    // What is for all first; what is for this master takes its place.
    for (const Binding& One : m_Bindings)
    {
        if (One.m_Master.empty())
        {
            Set(Target, One);
        }
    }

    for (const Binding& One : m_Bindings)
    {
        if (!One.m_Master.empty() && One.m_Master == Master)
        {
            Set(Target, One);
        }
    }
}

} // namespace tp::gx
