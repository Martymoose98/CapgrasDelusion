#pragma once

#include <string>
#include <vector>

#include "libtp/gx/MaterialPipeline.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Resources.h"

namespace tp::gx
{

/**
 * @brief What a pass hands to every material that it draws, by the names in the shaders; a shader takes what it knows. Ours: in retail
 * each pass has a function that is called for every mesh and sets them.
 */
class PassBindings
{
public:
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    void Clear(void) noexcept;

    /** @brief Only for one master material, when one is named; that comes before what is for all. */
    void AddConstants(const char* Name, rhi::RefPtr<rhi::ConstantBufferView> View, const char* Master = "");
    void AddTexture(const char* Name, rhi::RefPtr<rhi::TextureView> View, PassSampler Sampler, const char* Master = "");

    void Apply(rhi::DescriptorSet& Set, const char* Master) const;

private:
    struct Binding
    {
        std::string m_Name;
        std::string m_Master;
        rhi::RefPtr<rhi::ConstantBufferView> m_Constants;
        rhi::RefPtr<rhi::TextureView> m_Texture;
        PassSampler m_Sampler = PassSampler::Default;
        bool m_bIsTexture = false;
    };

    void Set(rhi::DescriptorSet& Target, const Binding& One) const;

    std::vector<Binding> m_Bindings;
};

} // namespace tp::gx
