#pragma once

#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::rs
{

/** @brief The numbers of pseudo_light_accum_buffer_p, by its reflection. */
struct CbPseudoLightAccumBuffer
{
    uint32_t m_bEnableAlbedoDiv = 1; // 0x14130E428, which nothing changes (inferred)
    float m_PixelLuminanceClampMax = -1.0f;
    float m_SkyPixelLuminance = -1.0f;
    float m_PaddingC = 0.0f;
};

/**
 * @brief The light that falls on what the camera sees, for the measuring of the exposure: the lit scene divided by the colour of its
 * surfaces, at half the size, so that a white room asks for the same exposure as a dark one. Class name from RTTI (vtable 0x140D04F80).
 */
class PassPseudoLightAccumBuffer
{
public:
    struct Inputs
    {
        rhi::RefPtr<rhi::TextureView> m_Light;           // sceneMap, target 2
        rhi::RefPtr<rhi::TextureView> m_HalfLinearDepth; // depthMap, target 22
        rhi::RefPtr<rhi::TextureView> m_BaseColor;       // texGBuffer0
        rhi::RefPtr<rhi::TextureView> m_Surface;         // texGBuffer1
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
    };

    /** @brief 0x1408C9070 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders);

    /** @brief Target 23, half the size of the frame, 0x1407EC6D0 (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief 0x1408C9300 (read). Behind PassLighting, before anything else adds to the light.
     * @param Exposure what the light of this frame has been multiplied by: the sky's own brightness is given without it.
     */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::LuminanceMeasure& Measure, float Exposure, uint32_t FrameSlot);

    const gx::PictureTarget& GetResult(void) const noexcept { return m_Target; }

private:
    ScreenProgram m_Program;
    ScreenTriangle m_Triangle;
    gx::PassConstants<CbPseudoLightAccumBuffer> m_Constants;
    gx::PictureTarget m_Target;
};

} // namespace tp::rs
