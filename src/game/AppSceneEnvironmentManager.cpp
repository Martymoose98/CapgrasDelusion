#include "game/AppSceneEnvironmentManager.h"

#include "capgras/Log.h"
#include "libtp/gx/Skylight.h"

AppSceneEnvironmentManager& AppSceneEnvironmentManager::GetInstance(void)
{
    static AppSceneEnvironmentManager s_Instance;

    return s_Instance;
}

void AppSceneEnvironmentManager::Sky::Load(const char* PackName)
{
    m_Wanted = tp::fwk::ResourceManager::GetInstance().Load(PackName);
    m_bIsChanging = m_bIsChanging || !m_bIsThere || m_Wanted.Get() != m_Current.Get();
}

void AppSceneEnvironmentManager::Sky::Update(const SkyLightSettings& Settings)
{
    if (m_bIsChanging && m_Wanted && m_Wanted->IsReady())
    {
        m_bIsChanging = false;

        if (const auto* Asset = m_Wanted->GetAsset<tp::gx::AssetSkylight>())
        {
            m_Light = {};
            Asset->SetTo(m_Light);
            m_bIsThere = true;
            m_Current = m_Wanted;
        }
        else
        {
            capgras::Log("%s has no light of a sky", m_Wanted->GetName().GetText());
        }
    }

    m_Light.m_DiffuseIntensity = Settings.m_DiffuseIntensity;
    m_Light.m_SpecularIntensity = Settings.m_SpecularIntensity;
    m_Light.m_bHasReferenceEv = Settings.m_bHasReferenceEv;
    m_Light.m_ReferenceEv = Settings.m_ReferenceEv;
}

void AppSceneEnvironmentManager::SetSkyLight(const char* PackName)
{
    if (PackName != nullptr)
    {
        m_Sky.Load(PackName);
    }
}

void AppSceneEnvironmentManager::SetSecondSkyLight(const char* PackName)
{
    if (PackName == nullptr)
    {
        m_SecondSky = {};
        return;
    }

    m_SecondSky.Load(PackName);
}

void AppSceneEnvironmentManager::Update(const StageSettings& Settings)
{
    m_Sky.Update(Settings.m_SkyLight);
    m_SecondSky.Update(Settings.m_SecondSkyLight);
}

bool AppSceneEnvironmentManager::IsLoading(void) const
{
    const auto IsSkyLoading = [](const Sky& Which) { return Which.m_Wanted && Which.m_Wanted->IsLoading(); };

    return IsSkyLoading(m_Sky) || IsSkyLoading(m_SecondSky);
}
