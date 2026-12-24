#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/gx/SceneMesh.h"
#include "libtp/gx/SceneSpotLight.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/ShadowCascades.h"

namespace tp::rs
{

/** @brief CbShadow: the sun's shadow maps for the shaders that read them; names and layout by their reflection. */
struct CbShadow
{
    int32_t m_SplitCount = 0;
    float m_ConstantBias0 = 0.0f;
    float m_SlopeScaleBias = 0.0f;
    float m_NormalOffsetScale = 0.0f;
    float m_SplitPosition[kMaxCascades] = {};
    float m_ShadowColor[4] = {};
    float m_ShadowLimit[2] = {};
    float m_ShadowMapSize[2] = {};
    K_MATH::CMatrix m_WorldToTexture[kMaxCascades];
    float m_BlendBands[kMaxCascades] = {};
    float m_CameraBias[kMaxCascades] = {};
    float m_CameraDirection[3] = {}; // from what is seen to the camera
    float m_ConstantBias1 = 0.0f;
    float m_ConstantBias2 = 0.0f;
    float m_ConstantBias3 = 0.0f;
    float m_Padding178[2] = {};
};

static_assert(offsetof(CbShadow, m_ShadowLimit) == 48);
static_assert(offsetof(CbShadow, m_WorldToTexture) == 64);
static_assert(offsetof(CbShadow, m_CameraBias) == 336);
static_assert(offsetof(CbShadow, m_ConstantBias1) == 364);
static_assert(sizeof(CbShadow) == 384);

/** @brief SystemCbShadowGenerate: a map for the shaders that draw into it. */
struct SystemCbShadowGenerate
{
    K_MATH::CMatrix m_WorldToMap;
    float m_LightDirection[3] = {};
    float m_NormalOffsetScale = 0.0f;
    float m_SlopeScaleBias = 0.0f;
    float m_ConstantBias = 0.0f; // retail writes it; the shaders do not read it
    float m_Padding58[2] = {};
};

static_assert(sizeof(SystemCbShadowGenerate) == 96);

/**
 * @brief The shadow maps. Class name from RTTI (vtable 0x140CFE298). Built: those of the sun and of spot lights. Not built: a pair of
 * half spheres for each point light (0x1408B5610); no lamp in the levels asks for them (measured).
 */
class PassShadow
{
public:
    static constexpr uint32_t kUsualMapSize = 2048; // System +0x51A8, set in its constructor (read)

    /** @brief The player's option, for every pass: 4096, 2048 or 1024 from the next Record on. System's slot 34 (read at its callers). */
    static void SetMapSize(uint32_t Size) noexcept { s_MapSize = Size; }

    /** @brief 0x1408B6200 (read). */
    bool Initialize(rhi::Device& Device);

    /**
     * @brief Draws everything that throws a shadow into each map that it can reach. 0x1408B6580, 0x1408B48E0 and 0x1408B58B0 (read).
     * @param Casters are culled for each map, by what Seen says about the size of a mesh.
     */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, std::span<gx::SceneMesh* const> Casters,
                const rhi::ConstantBufferView& Scene, const SunShadowSettings& Settings, const ShadowCamera& Camera,
                const gx::CullView& Seen, const K_MATH::CVector& Direction, uint32_t FrameSlot);

    /** @brief The map of every spot light that has one. In 0x1408B6580 and in 0x1408B5E00 (read). */
    static void RecordSpotLights(rhi::CommandList& Commands, std::span<gx::SceneMesh* const> Casters,
                                 const rhi::ConstantBufferView& Scene, std::span<const gx::SceneSpotLight* const> Lights,
                                 uint32_t FrameSlot);

    /** @brief How many maps the last Record has drawn, at least 1. 0x1408B61D0 (read). */
    uint32_t GetCascadeCount(void) const noexcept { return m_CascadeCount; }

    /** @brief CbShadow of the last Record. 0x1408B6160 (read). */
    const rhi::RefPtr<rhi::ConstantBufferView>& GetConstants(void) const noexcept { return m_ReadView; }
    const rhi::RefPtr<rhi::TextureView>& GetMap(uint32_t Cascade) const noexcept { return m_Maps[Cascade].m_View; }

private:
    static constexpr uint32_t kFramesInFlight = gx::SceneMesh::kFramesInFlight;

    struct Map
    {
        rhi::RefPtr<rhi::TextureView> m_View;
        rhi::RefPtr<rhi::DrawLump> m_Lump; // "shadow_lump"
        std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_Constants;
    };

    bool CreateMaps(rhi::Device& Device);
    void WriteConstants(const SunShadowSettings& Settings, const ShadowCamera& Camera, const SunCascades& Cascades,
                        const K_MATH::CVector& Direction, uint32_t FrameSlot);

    std::array<Map, kMaxCascades> m_Maps;
    rhi::RefPtr<rhi::Buffer> m_WriteConstants;
    rhi::RefPtr<rhi::Buffer> m_ReadConstants;
    rhi::RefPtr<rhi::ConstantBufferView> m_ReadView;
    uint32_t m_CascadeCount = 1;
    uint32_t m_MapSize = kUsualMapSize; // of the maps that are there

    static inline uint32_t s_MapSize = kUsualMapSize;
};

} // namespace tp::rs
