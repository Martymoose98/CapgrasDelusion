#pragma once

#include <array>
#include <cstdint>

#include "libtp/rs/ComputePass.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/**
 * @brief Looks up for every pixel how much of the sun reaches it, from the shadow maps, and smooths the result where the depth does not
 * jump. Class name from RTTI (vtable 0x140D049E8). The mask has the light in x and the depth, for the smoothing, in y.
 */
class PassShadowBlur
{
public:
    static constexpr uint32_t kFramesInFlight = gx::SceneMesh::kFramesInFlight;

    struct Inputs
    {
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        RenderSize m_Size;
    };

    /** @brief 0x1408C81F0 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408C8710 (read in parts). */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const PassShadow& Shadows, const Inputs& Sources,
                const ShadowBlurSettings& Wanted, uint32_t FrameSlot);

    /** @brief texShadowBlur of the lighting. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_bIsSmooth ? m_Smoothed.m_View : m_Mask.m_View; }

private:
    std::array<ScreenProgram, kMaxCascades + 1> m_Projections; // by the number of cascades
    ComputeProgram m_Smoothing;
    ScreenTriangle m_Triangle;
    ComputeTarget m_Mask;     // "ShadowProjection"
    ComputeTarget m_Smoothed; // "ShadowBlurCs"
    rhi::RefPtr<rhi::DrawLump> m_MaskLump;
    rhi::RefPtr<rhi::DrawLump> m_NoTargets;
    rhi::RefPtr<rhi::Buffer> m_SmoothingConstants; // CbBilateralBlur2D
    bool m_bIsSmooth = false;
};

} // namespace tp::rs
