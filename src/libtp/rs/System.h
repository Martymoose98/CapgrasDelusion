#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/math/KMath.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/FrameConstants.h"
#include "libtp/rs/MaterialPassInitializers.h"
#include "libtp/rs/PassGroupLighting.h"
#include "libtp/rs/PassLighting.h"
#include "libtp/rs/PassLinearDepthCompute.h"
#include "libtp/rs/PassOETF.h"
#include "libtp/rs/PassPostProcess.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/PassShadowBlur.h"
#include "libtp/rs/SceneLights.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief Where the picture is taken from. Ours; retail has it in the scene's camera node. */
struct SceneCamera
{
    K_MATH::CMatrix m_View;
    float m_VerticalFieldOfView = 0.0f; // radians
    float m_Near = 0.1f;
    float m_Far = 1000.0f;
};

/**
 * @brief The renderer of the scene. Class name from RTTI (tp::rs::System, a singleton with 39 passes; docs/renderer.md). Built so far: the
 * scene's constants, PassClear, PassPreZ, PassGBuffer, PassLinearDepthCompute, PassShadow, PassShadowBlur,
 * PassGroupLighting and PassLighting: the lamps and the sun with its shadows, but not the light of the sky; then PassPostProcess with the
 * display map alone, and PassOETF.
 */
class System
{
public:
    /** @brief The G-buffer's targets by what the shaders write into them (texGBuffer0 to 4, read in the shaders). */
    static constexpr uint32_t kGBufferCount = 5;

    /** @brief Brings the renderer's own shaders, too: System waits for them in Record. */
    bool Initialize(rhi::Device& Device);
    void Finalize(void);

    /** @brief The passes that are built, in retail's order. False when the targets cannot be made or the shaders are not there yet. */
    bool Record(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, const SceneLights& Lights,
                const SceneCamera& Camera, float Seconds, float DeltaSeconds, uint32_t Width, uint32_t Height);

    /** @brief A target of the last Record, for a shader to read; null before it. */
    const rhi::RefPtr<rhi::TextureView>& GetGBuffer(uint32_t Index) const noexcept { return m_GBufferViews[Index]; }
    const rhi::RefPtr<rhi::TextureView>& GetDepth(void) const noexcept { return m_DepthView; }

    /** @brief The light that comes from everything the camera sees, before the exposure to a screen. */
    const rhi::RefPtr<rhi::TextureView>& GetLight(void) const noexcept { return m_GroupLighting.GetResult(); }

    /** @brief What the post effects go by from the next Record on: a stage's settings. */
    gx::PfxSettings& GetPfxSettings(void) noexcept { return m_Effects.GetSettings(); }

    /** @brief The finished picture of the last Record, still linear: the place for the UI. */
    const gx::PictureTarget& GetPicture(void) const noexcept { return m_PostProcess.GetResult(); }

    /** @brief Brings the picture to the window, with black bars where it does not fit: the last pass. After a Record that worked. */
    void RecordOutput(rhi::CommandList& Commands, const rhi::DrawLump& Window, uint32_t WindowWidth, uint32_t WindowHeight);

private:
    static constexpr uint32_t kFramesInFlight = gx::SceneMesh::kFramesInFlight;

    bool CreateTargets(uint32_t Width, uint32_t Height);
    bool CreatePasses(void);

    /** @brief The camera of this frame and the last, and the light. 0x1407EDD40 (read), and what 0x1407E8710 fills. */
    void UpdateSystemBuffer(const SceneCamera& Camera, const SceneLights& Lights, float Seconds, float DeltaSeconds, uint32_t FrameSlot);

    /** @brief One of the renderer's fixed textures ("env_brdf.rtex"). Slot 11, 0x1407E5AB0 (read). */
    rhi::RefPtr<rhi::TextureView> FindResidentTexture(const char* FileName) const;
    void UpdateIndirectLight(const SceneLights& Lights);
    void SetSkyInputs(PassLighting::Inputs& Light, const SceneLights& Lights) const;
    void DrawMeshes(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, MaterialPass Pass, uint32_t FrameSlot) const;

    rhi::Device* m_pDevice = nullptr;
    fnd::SharedHandle<res::ResourcePack> m_ResidentShaders; // system/graphic/libtp/resident_shader
    fnd::SharedHandle<res::ResourcePack> m_Shaders;         // system/graphic/libtp/rs_shader
    fnd::SharedHandle<res::ResourcePack> m_EffectShaders;   // system/graphic/libtp/pfx_shader
    fnd::SharedHandle<res::ResourcePack> m_Textures;        // system/graphic/libtp/resident_texture
    bool m_bHasPasses = false;
    PassLinearDepthCompute m_LinearDepth;
    PassShadow m_Shadow;
    PassShadowBlur m_ShadowBlur;
    PassGroupLighting m_GroupLighting;
    PassLighting m_Lighting;
    gx::PfxSystem m_Effects; // slot 7
    PassPostProcess m_PostProcess;
    PassOETF m_Oetf;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    uint64_t m_Frame = 0;
    uint32_t m_FrameSlot = 0; // of the last Record
    FrameConstants m_Constants;
    gx::IndirectLight m_IndirectLight;
    SystemCbScene m_Scene;
    rhi::RefPtr<rhi::Buffer> m_SceneConstants;
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_SceneViews;
    rhi::RefPtr<rhi::ConstantBufferView> m_LightProbe;
    std::array<rhi::RefPtr<rhi::TextureView>, kGBufferCount> m_GBufferViews;
    rhi::RefPtr<rhi::TextureView> m_DepthView;
    rhi::RefPtr<rhi::DrawLump> m_NoTargets;
    rhi::RefPtr<rhi::DrawLump> m_PreZLump;    // "prez_lump"
    rhi::RefPtr<rhi::DrawLump> m_GBufferLump; // "gbuffer_lump"
    rhi::RefPtr<rhi::DrawLump> m_LightingLump; // "lighting_lump"
};

} // namespace tp::rs
