#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ComputePass.h"

namespace tp::rs
{

/** @brief The numbers of gen_ssao_mask_default_c, by its reflection. */
struct CbGenSsaoMaskCompute
{
    float m_View[4][4] = {}; // the shader does not read it
    float m_UvToView[4] = {};
    float m_InverseSize[2] = {}; // nor this
    float m_FarClip = 0.0f;
    float m_NearClip = 0.0f;
    float m_OutSize[4] = {}; // the size and one through it
    float m_InSize[4] = {};
    float m_ScreenRadius = 0.0f; // in pixels, at a distance of 1
    float m_Bias = 0.0f;
    float m_Intensity = 0.0f;
    float m_NegativeInverseSquaredRadius = 0.0f;
    float m_Multiplier = 1.0f;
    float m_AoScale = 0.0f;
    float m_InverseNearClipFadeDistance = 0.5f;
    float m_Padding9C = 0.0f;
};

static_assert(sizeof(CbGenSsaoMaskCompute) == 160);

/** @brief The numbers of the two blurring shaders, by their reflection. */
struct CbSsaoBlur
{
    float m_Size[4] = {};
    float m_Sharpness = 0.0f;
    float m_Padding14[3] = {};
};

/**
 * @brief How much of the sky every pixel sees past the surfaces round it, from the depth alone, at half the size: horizon-based ambient
 * occlusion. Class name from RTTI (vtable 0x140CF98D0).
 */
class PassSsaoCompute
{
public:
    struct Inputs
    {
        rhi::RefPtr<rhi::TextureView> m_HalfLinearDepth; // target 22
        float m_UvToView[2] = {};                        // SystemCbScene's
        float m_ProjectionScaleY = 1.0f;                 // the second number of the second row of the projection
        float m_Near = 0.0f;
        float m_Far = 0.0f;
    };

    /** @brief 0x1408A8300 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders);

    /** @brief Target 19, half the size of the frame: 0x1407EC6D0 (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408A8500 (read): the mask, then a blur across and one down that stop where the depth jumps. */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::SsaoSetting& Setting, uint32_t FrameSlot);

    /** @brief Red: 1 where nothing is in the way. Green: the depth. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Mask.m_View; }

    /** @brief In 0x1408A8500 (read). */
    static CbGenSsaoMaskCompute MakeConstants(const Inputs& Sources, const gx::SsaoSetting& Setting, uint32_t Width,
                                              uint32_t Height) noexcept;

private:
    static constexpr uint32_t kBlurCount = 2;

    ComputeProgram m_Generate;
    std::array<ComputeProgram, kBlurCount> m_Blurs; // across, down
    gx::PassConstants<CbGenSsaoMaskCompute> m_Constants;
    gx::PassConstants<CbSsaoBlur> m_BlurConstants; // retail has one for each blur, with the same numbers
    ComputeTarget m_Mask;
    ComputeTarget m_Between;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
};

} // namespace tp::rs
