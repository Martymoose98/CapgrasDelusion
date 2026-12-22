#pragma once

#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/math/KMath.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::rs
{

/**
 * @brief The dome with the picture of the sky. Class name from RTTI (vtable 0x140CE3868); the offsets are those of its half that belongs to
 * the renderer. Retail's can also show a panorama (+0x124) or a cube map; nothing sets the first, and the game has no sky for the second.
 */
struct SceneSkySphere
{
    static constexpr int32_t kColorChannels = 4;

    const gx::ResMesh* m_pDome = nullptr;                                 // +0x98
    rhi::RefPtr<rhi::TextureView> m_Texture;                              // +0xA0; without one it is default_sky_sphere.bc.rtex
    K_MATH::CVector m_Scale = { 1.0f, 1.0f, 1.0f };                       // +0xE8
    K_MATH::CQuaternion m_Rotation;                                       // +0xF4
    float m_MultipliedColor[kColorChannels] = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0x104, with the brightness in it
    float m_AddedColor[kColorChannels] = {};                              // +0x114
};

/** @brief The numbers of rs_sky_vv and rs_sky_sphere_p, by their reflection. */
struct CbSky
{
    float m_MulColor[SceneSkySphere::kColorChannels];
    float m_AddColor[SceneSkySphere::kColorChannels];
    float m_World[3][4];
};

static_assert(sizeof(CbSky) == 80);

/**
 * @brief Draws the sky into the light of the G-buffer, before anything else is in it; what is solid is drawn over it. The dome stands at
 * the middle of the world and does not follow the camera. Class name from RTTI (vtable 0x140D04408).
 */
class PassTextureSky
{
public:
    static constexpr uint32_t kFramesInFlight = gx::PassConstants<CbSky>::kFramesInFlight;

    /** @brief 0x1408C69A0 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const gx::PfxSystem& Effects,
                    rhi::RefPtr<rhi::TextureView> DefaultTexture);

    /** @param Light the G-buffer's third target, which the sky is drawn into. */
    bool CreateTargets(rhi::Device& Device, const rhi::RefPtr<rhi::RenderTargetView>& Light, uint32_t Width, uint32_t Height);

    /** @brief The constants of a sky at an exposure. In 0x1408C70B0 (read). */
    static CbSky MakeConstants(const SceneSkySphere& Sky, float Ev) noexcept;

    /** @brief 0x1408C70B0 (read). LightView is what the target of CreateTargets looks like to a shader. */
    void Record(rhi::CommandList& Commands, const SceneSkySphere& Sky, const rhi::RefPtr<rhi::ConstantBufferView>& Scene,
                const rhi::RefPtr<rhi::TextureView>& LightView, float Ev, uint32_t FrameSlot);

    /**
     * @brief The sky alone, a quarter of the picture's width and height: target 17. Retail makes it only for a fog that takes its colour
     * from the sky; ours always, since materials read it as well.
     */
    const rhi::RefPtr<rhi::TextureView>& GetCopy(void) const noexcept { return m_Copy.m_View; }

private:
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;
    gx::PassConstants<CbSky> m_Constants;
    rhi::RefPtr<rhi::TextureView> m_DefaultTexture;
    rhi::RefPtr<rhi::DrawLump> m_Target; // "texture_sky_lump"
    D3D11_VIEWPORT m_Viewport = {};
    ScreenTriangle m_Triangle;
    ScreenProgram m_CopyProgram;
    gx::PictureTarget m_Copy; // "texture_sky_fog_copy_lump"
};

} // namespace tp::rs
