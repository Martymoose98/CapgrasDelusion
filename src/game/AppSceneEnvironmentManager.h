#pragma once

#include "game/StageEnvironmentManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/SceneLight.h"
#include "libtp/rs/PassTextureSky.h"

/**
 * @brief Makes the lights of a scene out of the settings of a stage. Class name from RTTI. Built: the light of the two skies, and the
 * pictures of the sky, of the cube map fog and of the colours by brightness; the clouds are not. The sun and the exposure are the few lines
 * of MakeSunLight and tp::gx::SceneExposure, the fogs those of MakeSceneFogs.
 */
class AppSceneEnvironmentManager
{
public:
    static AppSceneEnvironmentManager& GetInstance(void);

    /**
     * @brief The PACK with a sky's light, "bg/skylight/...". The light changes when it is loaded; until then the one before stays.
     * 0x1400729B0 (read). Without a name retail asks for a PACK that was not shipped, so nothing changes.
     */
    void SetSkyLight(const char* PackName);

    /** @brief The same for a second sky, which some passes reflect instead; without a name there is none. 0x140072AF0 (read). */
    void SetSecondSkyLight(const char* PackName);

    /** @brief The PACK with the picture of the sky, "bg/skytexture/..."; without a name the renderer's default. 0x140072C10 (read). */
    void SetSkyTexture(const char* PackName);

    /** @brief The PACK with the row of colours of PfxSettings::m_Gradation; without a name there is none. 0x1400727F0 (read). */
    void SetGradationMap(const char* PackName);

    /**
     * @brief The PACK with the picture of the cube map fog, "bg/cubemap_fog/...". 0x140072530 (read). Without a name retail asks for one
     * for tests, "bg/debug/cubemap_fog_snow_sample01", which was not shipped, so nothing changes.
     */
    void SetCubemapFog(const char* PackName);

    /** @brief Takes over what has been loaded, and how bright it is now. The part of 0x140073A80 (read) that has to do with skies. */
    void Update(const StageSettings& Settings);

    /** @brief Lets go of the PACKs; before the resource manager ends. */
    void Finalize(void) { *this = AppSceneEnvironmentManager(); }

    bool IsLoading(void) const;

    /** @brief The light of the sky, or null as long as there is none. */
    const tp::gx::SceneSkyLight* GetSkyLight(void) const noexcept { return m_Sky.Get(); }
    const tp::gx::SceneSkyLight* GetSecondSkyLight(void) const noexcept { return m_SecondSky.Get(); }

    /** @brief The dome with the sky, or null until its mesh is loaded. */
    const tp::rs::SceneSkySphere* GetSkySphere(void) const noexcept { return m_SkySphere.m_pDome != nullptr ? &m_SkySphere : nullptr; }

    /** @brief Null as long as there is none. */
    const tp::rhi::RefPtr<tp::rhi::TextureView>& GetGradationMap(void) const noexcept { return m_GradationMap.m_View; }
    const tp::rhi::RefPtr<tp::rhi::TextureView>& GetCubemapFog(void) const noexcept { return m_CubemapFog.m_View; }

private:
    /** @brief A picture, and the PACK that it is to come from next. Until that one is loaded the picture before stays. */
    struct Picture
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Wanted;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Current; // holds the texture
        tp::rhi::RefPtr<tp::rhi::TextureView> m_View;

        void Load(const char* PackName);
        void Update(bool IsCube);
        bool IsLoading(void) const { return m_Wanted && m_Wanted->IsLoading(); }
    };

    /** @brief A light, and the PACK that it is to have next. */
    struct Sky
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Wanted;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Current; // holds the textures of the light
        bool m_bIsChanging = false;
        bool m_bIsThere = false;
        tp::gx::SceneSkyLight m_Light;

        void Load(const char* PackName);
        void Update(const SkyLightSettings& Settings);
        const tp::gx::SceneSkyLight* Get(void) const noexcept { return m_bIsThere ? &m_Light : nullptr; }
    };

    void UpdateSkySphere(const SkySettings& Settings);

    Sky m_Sky;       // +0x170 to +0x180, the node +0x200
    Sky m_SecondSky; // +0x188 to +0x198, the node +0x208

    Picture m_GradationMap; // +0x1A0 to +0x1B0
    Picture m_CubemapFog;   // +0x1D0 to +0x1E0, the node +0x228

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Dome;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_WantedTexture;  // +0x1C0
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_CurrentTexture; // +0x1C8, holds the texture of the dome
    tp::rs::SceneSkySphere m_SkySphere;                            // the node +0x230
};
