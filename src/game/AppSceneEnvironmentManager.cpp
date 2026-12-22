#include "game/AppSceneEnvironmentManager.h"

#include <algorithm>
#include <iterator>
#include <utility>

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

void AppSceneEnvironmentManager::SetSkyTexture(const char* PackName)
{
    if (PackName == nullptr)
    {
        m_WantedTexture.Reset();
        m_CurrentTexture.Reset();
        m_SkySphere.m_Texture.Reset();
        return;
    }

    m_WantedTexture = tp::fwk::ResourceManager::GetInstance().Load(PackName);
}

/** @brief The first resource of a kind, as 0x1407B40B0 finds it (read). */
template <typename T>
static const T* FindFirst(const tp::res::ResourcePack& Pack) noexcept
{
    for (const auto& File : Pack.GetResources())
    {
        if (const auto* Found = dynamic_cast<const T*>(File.get()))
        {
            return Found;
        }
    }

    return nullptr;
}

void AppSceneEnvironmentManager::Picture::Load(const char* PackName)
{
    m_Wanted = tp::fwk::ResourceManager::GetInstance().Load(PackName);
}

void AppSceneEnvironmentManager::Picture::Update(bool IsCube)
{
    if (!m_Wanted || !m_Wanted->IsReady())
    {
        return;
    }

    const auto* Texture = FindFirst<tp::gx::ResTexture>(*m_Wanted);
    const tp::gx::tpGxTexHead* Head = Texture != nullptr ? Texture->GetTexHead() : nullptr;

    if (Head != nullptr && (Head->m_Dimension == tp::gx::TexDimension::Cube) == IsCube)
    {
        m_View = Texture->GetTextureView();
        m_Current = m_Wanted;
    }
    else
    {
        capgras::Log("%s does not have the picture that is wanted", m_Wanted->GetName().GetText());
    }

    m_Wanted.Reset();
}

void AppSceneEnvironmentManager::SetGradationMap(const char* PackName)
{
    if (PackName == nullptr)
    {
        m_GradationMap = {};
        return;
    }

    m_GradationMap.Load(PackName);
}

void AppSceneEnvironmentManager::SetCubemapFog(const char* PackName)
{
    if (PackName != nullptr)
    {
        m_CubemapFog.Load(PackName);
    }
}

/** @brief The parts of CreateNodes, 0x140072E40, and 0x140073A80 (read) that have to do with the dome. */
void AppSceneEnvironmentManager::UpdateSkySphere(const SkySettings& Settings)
{
    if (!m_Dome)
    {
        m_Dome = tp::fwk::ResourceManager::GetInstance().Load("bg/skydome/default/msh_skydome");
    }

    if (m_SkySphere.m_pDome == nullptr && m_Dome->IsReady())
    {
        m_SkySphere.m_pDome = FindFirst<tp::gx::ResMesh>(*m_Dome);
    }

    if (m_WantedTexture && m_WantedTexture->IsReady())
    {
        const auto* Texture = FindFirst<tp::gx::ResTexture>(*m_WantedTexture);

        if (Texture != nullptr && Texture->GetTexHead() != nullptr && Texture->GetTexHead()->m_Dimension == tp::gx::TexDimension::Cube)
        {
            capgras::NotBuilt(0x1408C7881, "a sky that is a cube map");
        }

        m_SkySphere.m_Texture = Texture != nullptr ? Texture->GetTextureView() : tp::rhi::RefPtr<tp::rhi::TextureView>();
        m_CurrentTexture = std::move(m_WantedTexture);
        m_WantedTexture.Reset();
    }

    m_SkySphere.m_Scale = Settings.m_Scale;
    m_SkySphere.m_Rotation = tp::K_MATH::MakeRotationYxz(Settings.m_Angles);
    std::copy(std::begin(Settings.m_MultipliedColor), std::end(Settings.m_MultipliedColor), m_SkySphere.m_MultipliedColor);
    std::copy(std::begin(Settings.m_AddedColor), std::end(Settings.m_AddedColor), m_SkySphere.m_AddedColor);
}

void AppSceneEnvironmentManager::Update(const StageSettings& Settings)
{
    m_Sky.Update(Settings.m_SkyLight);
    m_SecondSky.Update(Settings.m_SecondSkyLight);
    m_GradationMap.Update(false);
    m_CubemapFog.Update(true);
    UpdateSkySphere(Settings.m_Sky);
}

bool AppSceneEnvironmentManager::IsLoading(void) const
{
    const auto IsSkyLoading = [](const Sky& Which) { return Which.m_Wanted && Which.m_Wanted->IsLoading(); };

    return IsSkyLoading(m_Sky) || IsSkyLoading(m_SecondSky) || m_GradationMap.IsLoading() || m_CubemapFog.IsLoading() ||
           (m_Dome && m_Dome->IsLoading()) || (m_WantedTexture && m_WantedTexture->IsLoading());
}
