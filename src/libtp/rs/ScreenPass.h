#pragma once

#include <cstdint>
#include <span>

#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"

namespace tp::rs
{

/** @brief The one triangle that covers the whole picture, at the far plane. tp::rs::System +0x1B8; slot 15, 0x1407E58B0, draws it (read). */
class ScreenTriangle
{
public:
    bool Initialize(rhi::Device& Device);

    /** @brief The other one, GxCentral's: four numbers a corner, for full_screen_post1_vv, which passes the depth on. 0x1407D0370. */
    bool InitializeAtFarPlane(rhi::Device& Device);

    /** @brief What a pipeline needs for that one. */
    static std::span<const D3D11_INPUT_ELEMENT_DESC> GetFarPlaneElements(void) noexcept;

    void Draw(rhi::CommandList& Commands) const;

private:
    rhi::RefPtr<rhi::VertexBufferView> m_Vertices;
};

/** @brief A shader of the PACK by its file's name ("pfx_vv.shbin"); null, with a line in the log, when it is not there. */
rhi::RefPtr<rhi::Shader> FindShader(const res::ResourcePack& Shaders, const char* FileName);

/** @brief A pixel shader of the renderer that runs over the whole picture. Ours; retail's passes each keep these. */
struct ScreenProgram
{
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;

    /**
     * @brief The rest of State is taken as it is given. False when the PACK does not have the shader.
     * @param State its vertex shader, when there is one, has to take the triangle's corners: pfx_vv does; without one it is rs_quad_vv.
     * Its input elements are those of the common triangle unless it has others.
     */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const char* FileName, rhi::PipelineDesc State);

    /** @brief A set in which nothing is bound yet. */
    rhi::RefPtr<rhi::DescriptorSet> CreateSet(void) const;

    /** @brief Inside of a render pass. */
    void Draw(rhi::CommandList& Commands, const rhi::DescriptorSet& Set, const ScreenTriangle& Triangle) const;
};

} // namespace tp::rs
