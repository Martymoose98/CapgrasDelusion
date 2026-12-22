#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/gx/SceneFog.h"
#include "libtp/xon/Bxon.h"

/**
 * @brief The fogs in the record of a stage or of one of its areas, with the same layout in both. What the numbers are for is read in
 * 0x140362D60 (from the record to the settings), in AppSceneEnvironmentManager's update, 0x140073A80, and in CGameTask::Draw, 0x14070CC20
 * (from the settings to the renderer's nodes).
 */
struct StageFogs
{
    struct Fog
    {
        float m_StartDistance;
        float m_EndDistance;
        float m_ClipDistance; // below 0: the camera's far clip distance
        float m_Density;
        float m_Color[4];
        uint8_t m_bEnabled; // nothing was found that reads it: see MakeSceneFogs
        tp::gx::FogMode m_Mode;
        uint8_t m_Filler22[2];
    };

    struct HeightLayer
    {
        float m_Color[4];
        float m_Height;
        float m_HeightFalloff;
        float m_Density;
        float m_StartDistance;
        float m_CutoffDistance;
        float m_MaxOpacity;
    };

    struct SkyTextureFog
    {
        float m_StartDistance;
        float m_EndDistance;
        float m_ClipDistance;
        float m_Density;
        uint8_t m_bEnabled;
        tp::gx::FogMode m_Mode;
        uint8_t m_Filler12[2];
    };

    struct CubemapFog
    {
        uint32_t m_PackName[2]; // of its picture, "bg/cubemap_fog/..."
        float m_StartDistance;
        float m_EndDistance;
        float m_LightFalloff;
        float m_Angles[3]; // degrees
        float m_Density;
        uint8_t m_bEnabled;
        tp::gx::FogMode m_Mode;
        uint8_t m_Filler26[2];

        /** @brief Null for none. Only a record in its file knows it: the name is given by how far away it lies, so a copy does not. */
        const char* GetPackNameInFile(void) const noexcept;
    };

    Fog m_Fog;
    HeightLayer m_HeightLayers[tp::gx::SceneHeightFog::kLayerCount];
    uint8_t m_bHeightFog; // nothing was found that reads it, either
    uint8_t m_bHeightLayers[tp::gx::SceneHeightFog::kLayerCount];
    uint8_t m_Filler77;
    tp::gx::VolumeFogSetting m_VolumeFog;
    SkyTextureFog m_SkyTextureFog;
    CubemapFog m_CubemapFog;
};

static_assert(offsetof(StageFogs, m_bHeightFog) == 116);
static_assert(offsetof(StageFogs, m_SkyTextureFog) == 156);
static_assert(offsetof(StageFogs, m_CubemapFog) == 176);
static_assert(sizeof(StageFogs) == 216);

/** @brief Numbers along a straight line, switches at once. A part of 0x1403674E0 (read). */
StageFogs BlendFogs(const StageFogs& From, const StageFogs& To, float Share) noexcept;

/**
 * @brief From a stage's settings to the scene. The fog and the height fog are always there: retail makes their nodes visible once and never
 * looks at their switches (three functions read them, and those only copy; inferred), which 39 and 35 of the 76 stages have off (measured).
 */
tp::gx::SceneFogs MakeSceneFogs(const StageFogs& Settings) noexcept;
