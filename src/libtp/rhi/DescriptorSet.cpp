#include "libtp/rhi/DescriptorSet.h"

#include <algorithm>
#include <bit>

namespace tp::rhi
{

// ---- Which registers there are -------------------------------------------------------------------------------------

DescriptorSetLayout::DescriptorSetLayout(std::initializer_list<const Shader*> Shaders)
{
    for (const Shader* Source : Shaders)
    {
        if (Source != nullptr)
        {
            Add(*Source);
        }
    }
}

DescriptorSetLayout::DescriptorSetLayout(const PipelineState& Pipeline)
    : DescriptorSetLayout({ Pipeline.GetShader(StageMask_Vertex), Pipeline.GetShader(StageMask_Pixel),
                            Pipeline.GetShader(StageMask_Geometry), Pipeline.GetShader(StageMask_Domain),
                            Pipeline.GetShader(StageMask_Hull), Pipeline.GetShader(StageMask_Compute) })
{}

void DescriptorSetLayout::Add(const Shader& Source)
{
    const ShaderReflection& Reflection = Source.GetReflection();
    const uint32_t Stage = Source.GetStage();

    for (const ShaderReflection::ConstantBuffer& Constants : Reflection.m_ConstantBuffers)
    {
        AddElement(Constants.m_Name, DescriptorType::ConstantBuffer, Constants.m_Register, Stage);
    }

    for (const ShaderReflection::Binding& Resource : Reflection.m_Resources)
    {
        AddElement(Resource.m_Name, DescriptorType::ShaderResource, Resource.m_Register, Stage);
    }

    for (const ShaderReflection::Binding& Output : Reflection.m_Outputs)
    {
        AddElement(Output.m_Name, DescriptorType::UnorderedAccess, Output.m_Register, Stage);
    }

    for (const ShaderReflection::Binding& State : Reflection.m_Samplers)
    {
        AddElement(State.m_Name, DescriptorType::Sampler, State.m_Register, Stage);
    }

    m_SamplerNames.insert(m_SamplerNames.end(), Source.GetSamplerNames().begin(), Source.GetSamplerNames().end());
}

void DescriptorSetLayout::AddElement(const std::string& Name, DescriptorType Type, uint32_t Register, uint32_t Stage)
{
    const auto IsSame = [&](const Element& Known) { return Known.m_Type == Type && Known.m_Register == Register && Known.m_Name == Name; };
    const auto Found = std::find_if(m_Elements.begin(), m_Elements.end(), IsSame);

    if (Found != m_Elements.end())
    {
        Found->m_Stages |= Stage;
    }
    else
    {
        m_Elements.push_back({ Name, Type, Register, Stage });
    }
}

bool DescriptorSetLayout::Has(const char* Name) const noexcept
{
    return std::any_of(m_Elements.begin(), m_Elements.end(), [Name](const Element& Known) { return Known.m_Name == Name; });
}

std::string DescriptorSetLayout::GetSamplerName(const char* Texture) const
{
    const auto IsIt = [Texture](const auto& Pair) { return Pair.first == Texture; };
    const auto Found = std::find_if(m_SamplerNames.begin(), m_SamplerNames.end(), IsIt);

    if (Found != m_SamplerNames.end())
    {
        return Found->second;
    }

    const std::string Usual = std::string(Texture) + "_s";

    return Has(Usual.c_str()) ? Usual : std::string();
}

// ---- What is in them -----------------------------------------------------------------------------------------------

DescriptorSet::Element& DescriptorSet::Take(DescriptorType Type, uint32_t Register, uint32_t Stages)
{
    const auto IsSame = [=](const Element& Known)
    { return Known.m_Type == Type && Known.m_Register == Register && Known.m_Stages == Stages; };
    const auto Found = std::find_if(m_Elements.begin(), m_Elements.end(), IsSame);

    if (Found != m_Elements.end())
    {
        return *Found;
    }

    return m_Elements.emplace_back(Element{ Type, Register, Stages, {}, {}, {}, {} });
}

void DescriptorSet::SetTexture(uint32_t Register, uint32_t Stages, RefPtr<ShaderResourceView> View)
{
    Take(DescriptorType::ShaderResource, Register, Stages).m_View = std::move(View);
}

void DescriptorSet::SetSampler(uint32_t Register, uint32_t Stages, RefPtr<Sampler> State)
{
    Take(DescriptorType::Sampler, Register, Stages).m_Sampler = std::move(State);
}

void DescriptorSet::SetConstants(uint32_t Register, uint32_t Stages, RefPtr<ConstantBufferView> View)
{
    Take(DescriptorType::ConstantBuffer, Register, Stages).m_Constants = std::move(View);
}

void DescriptorSet::SetOutput(uint32_t Register, uint32_t Stages, RefPtr<UnorderedAccessView> View)
{
    Take(DescriptorType::UnorderedAccess, Register, Stages).m_Output = std::move(View);
}

template <typename T, typename Setter>
bool DescriptorSet::SetByName(const char* Name, DescriptorType Type, const RefPtr<T>& Object, Setter Function)
{
    bool IsKnown = false;

    if (m_Layout)
    {
        for (const DescriptorSetLayout::Element& Known : m_Layout->GetElements())
        {
            if (Known.m_Type == Type && Known.m_Name == Name)
            {
                (this->*Function)(Known.m_Register, Known.m_Stages, Object);
                IsKnown = true;
            }
        }
    }

    return IsKnown;
}

bool DescriptorSet::SetConstants(const char* Name, RefPtr<ConstantBufferView> View)
{
    using Setter = void (DescriptorSet::*)(uint32_t, uint32_t, RefPtr<ConstantBufferView>);

    return SetByName(Name, DescriptorType::ConstantBuffer, View, static_cast<Setter>(&DescriptorSet::SetConstants));
}

bool DescriptorSet::SetTexture(const char* Name, RefPtr<ShaderResourceView> View)
{
    using Setter = void (DescriptorSet::*)(uint32_t, uint32_t, RefPtr<ShaderResourceView>);

    return SetByName(Name, DescriptorType::ShaderResource, View, static_cast<Setter>(&DescriptorSet::SetTexture));
}

bool DescriptorSet::SetSampler(const char* Name, RefPtr<Sampler> State)
{
    using Setter = void (DescriptorSet::*)(uint32_t, uint32_t, RefPtr<Sampler>);

    return SetByName(Name, DescriptorType::Sampler, State, static_cast<Setter>(&DescriptorSet::SetSampler));
}

bool DescriptorSet::SetOutput(const char* Name, RefPtr<UnorderedAccessView> View)
{
    using Setter = void (DescriptorSet::*)(uint32_t, uint32_t, RefPtr<UnorderedAccessView>);

    return SetByName(Name, DescriptorType::UnorderedAccess, View, static_cast<Setter>(&DescriptorSet::SetOutput));
}

bool DescriptorSet::SetTexture(const char* Name, RefPtr<ShaderResourceView> View, RefPtr<Sampler> State)
{
    if (!SetTexture(Name, std::move(View)))
    {
        return false;
    }

    SetSampler(m_Layout->GetSamplerName(Name).c_str(), std::move(State));

    return true;
}

std::vector<std::string> DescriptorSet::GetMissing(void) const
{
    std::vector<std::string> Names;

    for (const DescriptorSetLayout::Element& Known : m_Layout ? m_Layout->GetElements() : std::vector<DescriptorSetLayout::Element>())
    {
        const auto IsIt = [&Known](const Element& Set)
        { return Set.m_Type == Known.m_Type && Set.m_Register == Known.m_Register && Set.m_Stages == Known.m_Stages; };

        if (std::none_of(m_Elements.begin(), m_Elements.end(), IsIt))
        {
            Names.push_back(Known.m_Name);
        }
    }

    return Names;
}

} // namespace tp::rhi
