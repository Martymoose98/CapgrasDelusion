#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/gx/SceneFog.h"
#include "libtp/rs/FogConstants.h"
#include "libtp/rs/ScreenPass.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The camera as tp::gx has it for its own shaders: CbScene of GxCentral, by their reflection. */
struct GxCbScene
{
    Matrix3x4 m_WorldToView;
    K_MATH::CMatrix m_WorldToClip;
    K_MATH::CMatrix m_ViewToClip;
    Matrix3x4 m_ViewToWorld;
    float m_ScreenInfo[4] = {};    // the second is the far clip distance; near, width and height for the others are inferred
    float m_FrustumCorner[4] = {}; // of the far plane: to the right, up, away
    Matrix3x4 m_PreviousWorldToView;
    K_MATH::CMatrix m_PreviousWorldToClip;
    K_MATH::CMatrix m_PreviousViewToClip;
    Matrix3x4 m_PreviousViewToWorld;

    explicit GxCbScene(const SystemCbScene& Scene) noexcept;
};

static_assert(sizeof(GxCbScene) == 480);

/** @brief The size of what copy_buffer_for_skytex_p reads, and one through it. */
struct CbCopyBufferSkyTextureFog
{
    float m_Size[4] = {};
};

static_assert(sizeof(CbCopyBufferSkyTextureFog) == 16);

/**
 * @brief Lays the fogs over the lit scene, but not over the sky, where nothing has been drawn. Class name from RTTI (vtable 0x140CFBB20).
 * The transparent things that come later apply the same fogs themselves, by FogConstants.
 */
class PassFog
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        const gx::SceneFogs* m_pFogs = nullptr;
        const FogConstants* m_pConstants = nullptr;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        rhi::RefPtr<rhi::TextureView> m_Sky; // what PassTextureSky keeps
    };

    /** @brief 0x1408AEF60 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders, const res::ResourcePack& EffectShaders);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief 0x1408AFAF0 (read).
     * @param Light the target of the lit scene with the scene's depth.
     */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, uint32_t Width, uint32_t Height,
                uint32_t FrameSlot);

private:
    static constexpr uint32_t kModeCount = 3;

    static constexpr uint32_t kSkyLevelCount = 3;

    using ModePrograms = std::array<ScreenProgram, kModeCount>;

    /** @brief The sky with nothing small left in it: halved twice, and then every pixel the mean of nine. 0x1408B0370 (read). */
    void BlurSky(rhi::CommandList& Commands, const rhi::RefPtr<rhi::TextureView>& Sky,
                 const rhi::RefPtr<rhi::ConstantBufferView>& Resolution, uint32_t FrameSlot);

    ModePrograms m_Fog;        // +0x5A8
    ScreenProgram m_HeightFog; // +0x5D8
    ModePrograms m_BothFogs;   // +0x5E8: a fog and a height fog in one draw
    ModePrograms m_CubemapFog; // +0x668
    ModePrograms m_SkyFog;     // +0x618
    ScreenProgram m_Copy;      // +0x648
    ScreenProgram m_SkyBlur;   // +0x658
    ScreenTriangle m_Triangle;
    ScreenTriangle m_CopyTriangle;
    std::array<gx::PictureTarget, kSkyLevelCount> m_SkyLevels; // "PassFogDownscale"; in retail one texture with so many mips
    gx::PictureTarget m_BlurredSky;
    gx::PassConstants<CbCopyBufferSkyTextureFog> m_CopyConstants; // +0x698
    gx::PassConstants<GxCbScene> m_Scene;
};

} // namespace tp::rs
