#include "game/SceneSurroundings.h"

#include <span>

#include "capgras/Log.h"
#include "game/AppSceneEnvironmentManager.h"
#include "game/BgManager.h"
#include "game/ScreenEffects.h"
#include "game/StageEnvironmentManager.h"
#include "game/SystemSettings.h"

void SceneSurroundings::Update(tp::rs::System& Renderer, float DeltaSeconds)
{
    const StageSettings& Settings = StageEnvironmentManager::GetInstance().GetSettings();
    const tp::gx::ExposureSettings Exposure = MakeExposureSettings(Settings);
    const std::optional<float> Measured = Renderer.GetMeasuredEv();

    AppSceneEnvironmentManager::GetInstance().Update(Settings);
    m_Exposure.SetSettings(Exposure);
    m_Exposure.Update(Measured, DeltaSeconds);

    if (!m_bHasMeasured && Measured && Exposure.m_bIsAutomatic)
    {
        m_bHasMeasured = true;
        capgras::Log("the picture asks for an exposure of %.2f; the stage allows %.2f to %.2f", *Measured, Exposure.m_LeastEv,
                     Exposure.m_GreatestEv);
    }

    tp::gx::PfxSettings& Effects = Renderer.GetPfxSettings();
    Effects.m_DisplayMap = Settings.m_DisplayMap;
    Effects.m_Gradient = Settings.m_Gradient;
    Effects.m_Bloom = Settings.m_Bloom;
    Effects.m_Ssao = Settings.m_Ssao;
    Effects.m_Ssr = Settings.m_Reflections;
    Effects.m_Dof = Settings.m_Dof;
    Effects.m_ColorFilter = Settings.m_ColorFilter;
    Effects.m_Grading = Settings.m_Grading;
    Effects.m_Gradation = Settings.m_Gradation;
    Effects.m_LightStreak = Settings.m_LightStreak;
    Effects.m_LightShaft = Settings.m_LightShaft;
    Effects.m_HeatShimmer = Settings.m_HeatShimmer;
    snow::ScreenEffects::GetInstance().Update(DeltaSeconds);
    snow::ScreenEffects::GetInstance().Fill(Effects);
    Renderer.SetGradationMap(AppSceneEnvironmentManager::GetInstance().GetGradationMap());
    Effects.m_Measure = MakeLuminanceMeasure(Settings);

    // What the player wants to see of it. In 0x14035A120 (read).
    const SystemSettings::Picture& Wanted = SystemSettings::GetInstance().GetPicture();
    Effects.m_UserGamma = Wanted.m_Gamma;
    Effects.m_Taa.m_bEnabled = Wanted.m_bHasAntiAliasing;
    Effects.m_Fxaa.m_bEnabled = Wanted.m_bHasAntiAliasing;
    Effects.m_Ssao.m_bEnabled = Wanted.m_bHasAmbientOcclusion ? Effects.m_Ssao.m_bEnabled : 0;
    Effects.m_Ssr.m_bEnabled = Wanted.m_bHasReflections ? Effects.m_Ssr.m_bEnabled : 0;

    if (Wanted.m_Detail)
    {
        Renderer.SetLodOption(*Wanted.m_Detail);
    }
}

void SceneSurroundings::SetLights(tp::rs::SceneLights& Lights, std::optional<float> Ev) const
{
    const StageEnvironmentManager& Environment = StageEnvironmentManager::GetInstance();
    const AppSceneEnvironmentManager& Skies = AppSceneEnvironmentManager::GetInstance();
    const StageSettings& Settings = Environment.GetSettings();
    const std::span<const tp::gx::SceneLocalSkyLight> LocalSkies = BgManager::GetInstance().GetSceneLocalSkyLights();

    Lights.m_Sun = MakeSunLight(Settings);
    Lights.m_Ev = Ev.value_or(Environment.HasStage() ? m_Exposure.GetEv() : 0.0f);
    Lights.m_CharacterLight = Settings.m_CharacterLight;
    Lights.m_pSky = Skies.GetSkyLight();
    Lights.m_pSecondSky = Skies.GetSecondSkyLight();
    Lights.m_pSkySphere = Skies.GetSkySphere();
    Lights.m_pLocalSky = !LocalSkies.empty() ? &LocalSkies.front() : nullptr;

    // An automatic exposure ends where the picture's brightness less the compensation is, so without a measurement that is the best guess.
    Lights.m_MeasuredEv = m_Exposure.GetMeasuredEv().value_or(Lights.m_Ev + Settings.m_Exposure.m_Compensation);

    if (Environment.HasStage())
    {
        Lights.m_Fogs = MakeSceneFogs(Settings.m_Fogs);
        Lights.m_Fogs.m_CubemapFog.m_Texture = Skies.GetCubemapFog();
    }
}
