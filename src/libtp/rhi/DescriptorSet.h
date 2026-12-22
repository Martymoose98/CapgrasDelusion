#pragma once

#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include "libtp/rhi/PipelineState.h"
#include "libtp/rhi/Resources.h"

namespace tp::rhi
{

/**
 * @brief The kinds of a descriptor set's elements.
 *
 * Differs from retail on purpose: retail's four kinds are constants (1), a texture together with its sampler (2), a buffer (3) and an
 * output (4) (0x14079CF90, read). Ours binds textures and buffers alike and keeps the sampler apart, which gives Direct3D the same.
 */
enum class DescriptorType : uint8_t
{
    ConstantBuffer,
    ShaderResource,
    Sampler,
    UnorderedAccess,
};

/**
 * @brief The registers of some shaders by the names that the shaders give them. Class name from RTTI. Retail makes one from the
 * reflections of a pipeline's shaders and finds names by their hash (DescriptorResourceInfo, 0x1407A3580, inferred).
 */
class DescriptorSetLayout final : public ReferenceObject
{
public:
    struct Element
    {
        std::string m_Name;
        DescriptorType m_Type;
        uint32_t m_Register;
        uint32_t m_Stages;
    };

    /** @brief A name that several stages read from the same register is one element; from two registers, two. */
    explicit DescriptorSetLayout(std::initializer_list<const Shader*> Shaders);

    /** @brief All of a pipeline's shaders. */
    explicit DescriptorSetLayout(const PipelineState& Pipeline);

    const std::vector<Element>& GetElements(void) const noexcept { return m_Elements; }
    bool Has(const char* Name) const noexcept;

    /**
     * @brief The sampler that a shader reads this texture with, by its name: the one that the shader's file says, else the one that is
     * called like the texture and "_s", which is how the renderer's own shaders have it. Empty when there is none.
     */
    std::string GetSamplerName(const char* Texture) const;

private:
    void Add(const Shader& Source);
    void AddElement(const std::string& Name, DescriptorType Type, uint32_t Register, uint32_t Stage);

    std::vector<Element> m_Elements;
    Shader::SamplerNames m_SamplerNames;
};

/**
 * @brief The resources a pipeline reads and writes. Class name from RTTI (14 slots). The objects are set by register, or by the names of a
 * layout.
 */
class DescriptorSet final : public ReferenceObject
{
public:
    struct Element
    {
        DescriptorType m_Type;
        uint32_t m_Register;
        uint32_t m_Stages;
        RefPtr<ShaderResourceView> m_View;
        RefPtr<Sampler> m_Sampler;
        RefPtr<ConstantBufferView> m_Constants;
        RefPtr<UnorderedAccessView> m_Output;
    };

    DescriptorSet(void) = default;
    explicit DescriptorSet(RefPtr<DescriptorSetLayout> Layout) : m_Layout(std::move(Layout)) {}

    void SetConstants(uint32_t Register, uint32_t Stages, RefPtr<ConstantBufferView> View);
    void SetTexture(uint32_t Register, uint32_t Stages, RefPtr<ShaderResourceView> View);
    void SetSampler(uint32_t Register, uint32_t Stages, RefPtr<Sampler> State);
    void SetOutput(uint32_t Register, uint32_t Stages, RefPtr<UnorderedAccessView> View);

    /** @brief The same for a name of the layout. False when no shader has it: then there is nothing to set. */
    bool SetConstants(const char* Name, RefPtr<ConstantBufferView> View);
    bool SetTexture(const char* Name, RefPtr<ShaderResourceView> View);
    bool SetSampler(const char* Name, RefPtr<Sampler> State);
    bool SetOutput(const char* Name, RefPtr<UnorderedAccessView> View);

    /** @brief A texture together with the sampler that the shaders read it with. */
    bool SetTexture(const char* Name, RefPtr<ShaderResourceView> View, RefPtr<Sampler> State);

    const std::vector<Element>& GetElements(void) const noexcept { return m_Elements; }

    /** @brief The names of the layout that nothing has been set for. For finding what is missing; ours. */
    std::vector<std::string> GetMissing(void) const;

private:
    /** @brief The place for a register: what was there is replaced. */
    Element& Take(DescriptorType Type, uint32_t Register, uint32_t Stages);

    template <typename T, typename Setter>
    bool SetByName(const char* Name, DescriptorType Type, const RefPtr<T>& Object, Setter Function);

    RefPtr<DescriptorSetLayout> m_Layout;
    std::vector<Element> m_Elements;
};

} // namespace tp::rhi
