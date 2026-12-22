#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/gx/SceneFog.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SunShadowViews.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The numbers of the shaders rs_vfog_simple, by their reflection. */
struct CbVolumeFog
{
    float m_CameraPosition[3] = {};
    float m_Anisotropy = 0.0f;
    float m_FogColor[3] = {};
    float m_BetaS = 0.0f;
    float m_SunLightDirection[3] = {}; // the way the light goes
    float m_BetaA = 0.0f;              // retail's is 0 as well: the fog takes no light away
    float m_UvToView[2] = {};
    float m_FarClip = 0.0f;
    float m_FogRange = 0.0f;
    float m_CameraDirection[3] = {}; // the way it looks
    float m_Padding4C = 0.0f;
};

static_assert(sizeof(CbVolumeFog) == 80);

/** @brief The numbers of rs_bilateral_filter_p. */
struct CbVolumeFogBlur
{
    float m_Offset[2] = {};
    float m_Sharpness = 0.0f;
    float m_PaddingC = 0.0f;
};

static_assert(sizeof(CbVolumeFogBlur) == 16);

/**
 * @brief Light that the air scatters towards the camera wherever the sun reaches it: rays through the shadow maps. Class name from RTTI
 * (vtable 0x140CFFE18). It does not read PassShadowVolumeTexture.
 */
class PassVolumeFog
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        rhi::RefPtr<rhi::ConstantBufferView> m_SceneView;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        SunShadowViews m_Shadow;
        K_MATH::CVector m_SunDirection = { 0.0f, -1.0f, 0.0f }; // the way the light goes
        RenderSize m_Size;                                      // of the lit scene; the pass's own targets are always filled
    };

    /** @brief 0x1408BC5A0 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& EffectShaders);

    /** @brief A quarter of the frame's size on each side. */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief 0x1408BCEA0 (read).
     * @param Light the target of the lit scene; the fog is added to it.
     */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::VolumeFogSetting& Setting, const rhi::DrawLump& Light,
                uint32_t FrameSlot);

    static CbVolumeFog MakeConstants(const SystemCbScene& Scene, const gx::VolumeFogSetting& Setting,
                                     const K_MATH::CVector& SunDirection) noexcept;

private:
    static constexpr uint32_t kProgramCount = kMaxCascades + 1;
    static constexpr uint32_t kBlurCount = 2; // across, then down

    void RecordRays(rhi::CommandList& Commands, const Inputs& Sources, const gx::VolumeFogSetting& Setting, uint32_t FrameSlot);
    void RecordBlurs(rhi::CommandList& Commands, float Sharpness, uint32_t FrameSlot);

    std::array<ScreenProgram, kProgramCount> m_RayMarch; // by the number of shadow maps; +0x9A8
    ScreenProgram m_Blur;                                // +0x9F8
    ScreenProgram m_Upscale;                             // +0xA08
    ScreenTriangle m_Triangle;
    gx::PassConstants<CbVolumeFog> m_Constants;
    std::array<gx::PassConstants<CbVolumeFogBlur>, kBlurCount> m_BlurConstants;
    std::array<gx::PictureTarget, kBlurCount + 1> m_Targets;
};

} // namespace tp::rs
