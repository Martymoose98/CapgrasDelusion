#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ComputePass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The numbers of the ssr_compute shaders, by their reflection. The rows of a matrix lie in the registers. */
struct CbSsrMainCompute
{
    K_MATH::CMatrix m_Projection;
    K_MATH::CMatrix m_View;
    K_MATH::CMatrix m_InverseView;
    K_MATH::CMatrix m_PreviousViewProjection;
    float m_UvToView[4] = {};
    float m_OutSize[4] = {}; // the size and one through it
    float m_InSize[4] = {};
    float m_FarClip = 0.0f;
    float m_NearClip = 0.0f;
    float m_RayStridePixel = 1.0f;
    float m_MinThickness = 0.0f;
    float m_MaxThickness = 0.0f;
    float m_ThicknessMaxDistance = 0.0f;
    uint32_t m_FrameCount = 0;
    float m_Padding14C = 0.0f;
};

static_assert(sizeof(CbSsrMainCompute) == 336);

/**
 * @brief Follows the mirrored ray of every pixel through the depth of the picture until it goes behind something: where the pixel's
 * reflection is to be found. Class name from RTTI (vtable 0x140CFA548). PassSsrComposite looks there.
 */
class PassSsrCompute
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_HalfLinearDepth; // target 22
        rhi::RefPtr<rhi::TextureView> m_Normal;          // texGBuffer3
    };

    /** @brief 0x1408AACB0 (read): one shader for each of four qualities. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders);

    /** @brief Target 20, half the size of the frame: 0x1407EC6D0 (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408AAE90 (read). */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::SsrSetting& Setting, uint32_t FrameSlot);

    /** @brief ssrRayMap. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Rays.m_View; }

private:
    static constexpr uint32_t kQualityCount = 4;

    std::array<ComputeProgram, kQualityCount> m_Programs;
    gx::PassConstants<CbSsrMainCompute> m_Constants;
    ComputeTarget m_Rays;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    uint16_t m_FrameCount = 0; // retail counts with 16 bits, too
};

} // namespace tp::rs
