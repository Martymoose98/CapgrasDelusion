#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/gx/SceneMesh.h"
#include "libtp/math/KMath.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/MaterialPassInitializers.h"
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
 * scene's constants, PassClear, PassPreZ and PassGBuffer. The others report nothing yet, because nobody asks for their result: what is
 * shown is one of the G-buffer's targets.
 */
class System
{
public:
    /** @brief The G-buffer's targets by what the shaders write into them (texGBuffer0 to 4, read in the shaders). */
    static constexpr uint32_t kGBufferCount = 5;

    bool Initialize(rhi::Device& Device);
    void Finalize(void);

    /** @brief Clear, Pre-Z and G-Buffer for the meshes. False when the targets cannot be made. */
    bool Record(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, const SceneCamera& Camera, float Seconds,
                float DeltaSeconds, uint32_t Width, uint32_t Height);

    /** @brief A target of the last Record, for a shader to read; null before it. */
    const rhi::RefPtr<rhi::TextureView>& GetGBuffer(uint32_t Index) const noexcept { return m_GBufferViews[Index]; }
    const rhi::RefPtr<rhi::TextureView>& GetDepth(void) const noexcept { return m_DepthView; }

private:
    static constexpr uint32_t kFramesInFlight = gx::SceneMesh::kFramesInFlight;
    static constexpr uint32_t kLightProbeSize = 64; // SystemCbLightProbe, by the shaders' reflection

    bool CreateTargets(uint32_t Width, uint32_t Height);

    /** @brief The camera of this frame and the last. 0x1407EDD40; what is read of it are the names in the shaders. */
    void UpdateSystemBuffer(const SceneCamera& Camera, float Seconds, float DeltaSeconds, uint32_t FrameSlot);
    void DrawMeshes(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, MaterialPass Pass, uint32_t FrameSlot) const;

    rhi::Device* m_pDevice = nullptr;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    uint64_t m_Frame = 0;
    SystemCbScene m_Scene;
    rhi::RefPtr<rhi::Buffer> m_SceneConstants;
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_SceneViews;
    rhi::RefPtr<rhi::ConstantBufferView> m_LightProbe;
    std::array<rhi::RefPtr<rhi::TextureView>, kGBufferCount> m_GBufferViews;
    rhi::RefPtr<rhi::TextureView> m_DepthView;
    rhi::RefPtr<rhi::DrawLump> m_PreZLump;    // "prez_lump"
    rhi::RefPtr<rhi::DrawLump> m_GBufferLump; // "gbuffer_lump"
};

} // namespace tp::rs
