#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ComputePass.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The numbers of ssr_ray_resolve_c, by its reflection. */
struct CbSsrRayResolveParam
{
    K_MATH::CMatrix m_InverseView;
    K_MATH::CMatrix m_PreviousViewProjection;
    float m_UvToView[4] = {};
    float m_OutSize[4] = {}; // the size and one through it
    float m_InSize[4] = {};  // of the lit scene
    float m_FarClip = 0.0f;
    float m_NearClip = 0.0f;
    float m_TemporalRate = 0.0f;
    uint32_t m_FrameCount = 0;
};

static_assert(sizeof(CbSsrRayResolveParam) == 192);

/** @brief The numbers of ssr_composite_p, by its reflection. */
struct CbSsrCompositeParam
{
    K_MATH::CMatrix m_View;
    float m_UvToView[4] = {};
    float m_FarClip = 0.0f;
    float m_NearClip = 0.0f;
    float m_Intensity = 0.0f;
    float m_MaxLod = 0.0f; // the shader does not read it
};

static_assert(sizeof(CbSsrCompositeParam) == 96);

/** @brief The numbers of the two blurring shaders, by their reflection. */
struct CbSsrBlur
{
    float m_Size[4] = {};
    float m_Sharpness = 0.0f;
    float m_Padding14[3] = {};
};

/**
 * @brief Fetches the light from where the rays of PassSsrCompute have ended, mixes it with that of the last frame, blurs it, and adds it to
 * the scene by the roughness and the colour of the surfaces. Class name from RTTI (vtable 0x140CFA000).
 */
class PassSsrComposite
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_Light; // sceneMap: what the result is added to as well
        rhi::RefPtr<rhi::TextureView> m_Rays;
        rhi::RefPtr<rhi::TextureView> m_BaseColor; // texGBuffer0
        rhi::RefPtr<rhi::TextureView> m_Surface;   // texGBuffer1
        rhi::RefPtr<rhi::TextureView> m_Normal;    // texGBuffer3
        RenderSize m_Size;                         // of the lit scene
    };

    /** @brief 0x1408A9540 (read). It also loads ssr_downsample_p, which its Execute does not use. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders);

    /** @brief Target 21, half the size of the frame, for two frames, and one between the blurs (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief 0x1408A9AF0 (read).
     * @param Light the target of the lit scene without a depth.
     */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, const gx::SsrSetting& Setting,
                uint32_t FrameSlot);

    /** @brief For a frame without reflections: the next one starts without a last one. */
    void ForgetHistory(void) noexcept { m_bHasHistory = false; }

    /** @brief The reflected light of the last Record, before the surfaces' colours. */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Reflections[m_Current].m_View; }

private:
    static constexpr uint32_t kBlurCount = 2;
    static constexpr uint32_t kHistoryCount = 2;

    ComputeProgram m_Resolve;
    std::array<ComputeProgram, kBlurCount> m_Blurs; // across, down
    ScreenProgram m_Composite;
    ScreenTriangle m_Triangle;
    gx::PassConstants<CbSsrRayResolveParam> m_ResolveConstants;
    gx::PassConstants<CbSsrBlur> m_BlurConstants; // retail has one for each blur, with the same numbers
    gx::PassConstants<CbSsrCompositeParam> m_CompositeConstants;
    std::array<ComputeTarget, kHistoryCount> m_Reflections; // this frame's and the last one's
    std::array<rhi::RefPtr<rhi::DrawLump>, kHistoryCount> m_ReflectionLumps;
    ComputeTarget m_Between;
    uint32_t m_Current = 0;
    bool m_bHasHistory = false;
    uint32_t m_Width = 0; // of the lit scene
    uint32_t m_Height = 0;
};

} // namespace tp::rs
