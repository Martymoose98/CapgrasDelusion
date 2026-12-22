#include "game/BackgroundScene.h"

#include <algorithm>
#include <array>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/gi/GiManager.h"
#include "libtp/gi/ResEnlightenLightmapUV.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/rs/MaterialPassInitializers.h"

using tp::gx::SceneMesh;

SceneMesh* BackgroundScene::AddMesh(const tp::res::ResourcePack& Pack, std::span<const tp::K_MATH::CMatrix> Worlds,
                                    SceneMesh::Kind MeshKind, const tp::gx::MeshLightmap* Lightmap)
{
    auto Mesh = std::make_unique<SceneMesh>();

    if (!Mesh->Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), Pack, Worlds, MeshKind, Lightmap))
    {
        capgras::Log("%s cannot be drawn", Pack.GetName().GetText());
        return nullptr;
    }

    m_Box.Add(Mesh->GetWorldBox());
    m_Meshes.push_back(std::move(Mesh));

    return m_Meshes.back().get();
}

void BackgroundScene::CollectMeshes(void)
{
    const BgManager& Background = BgManager::GetInstance();
    const tp::res::ResourcePack* Lighting = Background.GetLighting();
    size_t LightmapCount = 0;

    for (const std::unique_ptr<BgManager::StaticMesh>& Source : Background.GetStaticMeshes())
    {
        tp::gx::MeshLightmap Lightmap;
        const bool HasLightmap = Lighting != nullptr && tp::gi::FindMeshLightmap(*Lighting, Source->m_Id, Lightmap);
        LightmapCount += HasLightmap ? 1 : 0;

        if (SceneMesh* Mesh = AddMesh(*Source->m_Pack, { &Source->m_World, 1 }, SceneMesh::Kind::Fixed, HasLightmap ? &Lightmap : nullptr))
        {
            Mesh->SetPartVisibility([&Source](const char* PartName) { return Source->GetPart(PartName); });
            m_SwitchedMeshes.push_back({ Mesh, Source.get(), Source->m_Switches.size() });
        }
    }

    for (const auto& [Hash, Source] : Background.GetInstancedMeshes())
    {
        using Place = BgManager::InstancedMesh::Instance;
        std::vector<Place> Places = Source.m_Instances;
        const auto FirstWithout = std::stable_partition(Places.begin(), Places.end(), [](const Place& One) { return One.m_bCastsShadow; });

        std::vector<tp::K_MATH::CMatrix> Worlds;
        std::transform(Places.begin(), Places.end(), std::back_inserter(Worlds), [](const Place& One) { return One.m_World; });

        if (SceneMesh* Mesh = AddMesh(*Source.m_Pack, Worlds, SceneMesh::Kind::Instanced, nullptr))
        {
            Mesh->SetPartVisibility(BgManager::InstancedMesh::GetPart);
            Mesh->SetShadowPlaces(static_cast<uint32_t>(FirstWithout - Places.begin()));
        }
    }

    std::array<size_t, static_cast<size_t>(tp::rs::MaterialPass::Count)> PartCounts = {};

    for (const std::unique_ptr<SceneMesh>& Mesh : m_Meshes)
    {
        for (uint32_t Pass = 0; Pass < PartCounts.size(); ++Pass)
        {
            PartCounts[Pass] += Mesh->GetPartCount(Pass);
        }
    }

    const auto CountOf = [&PartCounts](tp::rs::MaterialPass Pass) { return PartCounts[static_cast<size_t>(Pass)]; };
    capgras::Log("the level: %zu meshes from (%.1f %.1f %.1f) to (%.1f %.1f %.1f), %zu with a lightmap; draws: G-buffer %zu, transparent %zu, "
                 "distorting %zu",
                 m_Meshes.size(), m_Box.m_Min.m_X, m_Box.m_Min.m_Y, m_Box.m_Min.m_Z, m_Box.m_Max.m_X, m_Box.m_Max.m_Y, m_Box.m_Max.m_Z,
                 LightmapCount, CountOf(tp::rs::MaterialPass::GBuffer), CountOf(tp::rs::MaterialPass::Transparent),
                 CountOf(tp::rs::MaterialPass::Distortion));
}

static tp::gx::SpotLightDescription Describe(const SpotLight& Source)
{
    tp::gx::SpotLightDescription Description;
    Description.m_Position = Source.m_Position;
    Description.m_Direction = Source.m_Direction;
    std::copy_n(Source.m_Color, std::size(Description.m_Color), Description.m_Color);
    Description.m_Range = Source.m_Range;
    Description.m_Intensity = Source.m_Intensity;
    Description.m_InnerAngle = Source.m_InnerAngle;
    Description.m_OuterAngle = Source.m_OuterAngle;
    Description.m_ConstantBias = Source.m_ConstantBias;
    Description.m_SlopeScaleBias = Source.m_SlopeScaleBias;
    Description.m_NormalOffsetScale = Source.m_NormalOffsetScale;
    Description.m_CameraBias = Source.m_CameraBias;
    Description.m_MapSize = Source.m_ShadowMapSize;

    return Description;
}

void BackgroundScene::AddShadowLight(const SpotLight& Source)
{
    auto Light = std::make_unique<tp::gx::SceneSpotLight>();

    if (Light->Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), Describe(Source)))
    {
        m_ShadowLights.push_back({ std::move(Light), Source.m_Group });
    }
}

/** @brief A lamp as the pass for all lamps without a shadow takes it. */
static tp::rs::GroupLight MakeLamp(const PointLight& Source)
{
    tp::rs::GroupLight Lamp;
    Lamp.m_Position = Source.m_Position;
    std::copy_n(Source.m_Color, std::size(Lamp.m_Color), Lamp.m_Color);
    Lamp.m_Range = Source.m_Range;
    Lamp.m_Intensity = Source.m_Intensity;

    return Lamp;
}

static tp::rs::GroupLight MakeLamp(const SpotLight& Source)
{
    tp::rs::GroupLight Lamp;
    Lamp.m_Position = Source.m_Position;
    Lamp.m_Direction = Source.m_Direction;
    std::copy_n(Source.m_Color, std::size(Lamp.m_Color), Lamp.m_Color);
    Lamp.m_Range = Source.m_Range;
    Lamp.m_Intensity = Source.m_Intensity;
    Lamp.m_InnerAngle = Source.m_InnerAngle;
    Lamp.m_OuterAngle = Source.m_OuterAngle;
    Lamp.m_bIsSpot = true;

    return Lamp;
}

/** @brief A lamp for a scene: one that is there, unused and with a map of the right size, or a new one. Null when none can be made. */
tp::gx::SceneSpotLight* BackgroundScene::TakeSceneLight(const tp::gx::SpotLightDescription& Description)
{
    const auto Fits = [&Description](const SceneLight& Light)
    { return !Light.m_bIsUsed && Light.m_Light->GetDescription().m_MapSize == Description.m_MapSize; };
    const auto Found = std::ranges::find_if(m_SceneShadowLights, Fits);

    if (Found != m_SceneShadowLights.end())
    {
        Found->m_bIsUsed = true;
        Found->m_Light->Update(Description);

        return Found->m_Light.get();
    }

    auto New = std::make_unique<tp::gx::SceneSpotLight>();

    if (!New->Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), Description))
    {
        return nullptr;
    }

    return m_SceneShadowLights.emplace_back(std::move(New), true).m_Light.get();
}

void BackgroundScene::CollectSceneLights(void)
{
    const CLightMan& Lights = CLightMan::GetInstance();
    m_ShownLamps = m_Lamps;
    m_ShownSpotLights = m_SpotLights;
    std::ranges::for_each(m_SceneShadowLights, [](SceneLight& Light) { Light.m_bIsUsed = false; });
    std::ranges::transform(Lights.GetScenePointLights(), std::back_inserter(m_ShownLamps),
                           [](const PointLight& Source) { return MakeLamp(Source); });

    for (const SpotLight& Source : Lights.GetSceneSpotLights())
    {
        if (!Source.m_bCastsShadow)
        {
            m_ShownLamps.push_back(MakeLamp(Source));
        }
        else if (const tp::gx::SceneSpotLight* const pLight = TakeSceneLight(Describe(Source)))
        {
            m_ShownSpotLights.push_back(pLight);
        }
    }
}

void BackgroundScene::CollectLamps(void)
{
    const CLightMan& Lights = CLightMan::GetInstance();
    m_Lamps.clear();
    m_SpotLights.clear();
    m_GroupsOn = Lights.GetGroupsOn();

    for (const PointLight& Source : Lights.GetPointLights())
    {
        if (!Lights.IsGroupOn(Source.m_Group))
        {
            continue;
        }

        m_Lamps.push_back(MakeLamp(Source));
    }

    for (const SpotLight& Source : Lights.GetSpotLights())
    {
        if (Source.m_bCastsShadow || !Lights.IsGroupOn(Source.m_Group))
        {
            continue;
        }

        m_Lamps.push_back(MakeLamp(Source));
    }

    for (const ShadowLight& Light : m_ShadowLights)
    {
        if (Lights.IsGroupOn(Light.m_Group))
        {
            m_SpotLights.push_back(Light.m_Light.get());
        }
    }
}

void BackgroundScene::Collect(void)
{
    CollectMeshes();

    for (const SpotLight& Source : CLightMan::GetInstance().GetSpotLights())
    {
        if (Source.m_bCastsShadow)
        {
            AddShadowLight(Source);
        }
    }

    CollectLamps();

    // Rectangles and some points are never seen themselves: see LightSurfaces.
    const CLightMan& Lights = CLightMan::GetInstance();
    capgras::Log("the level: %zu lamps are on, and %zu with a shadow; %zu rectangles and %zu points shine on the surfaces only",
                 m_Lamps.size(), m_SpotLights.size(), Lights.GetRectangleLights().size(), Lights.GetBouncedPointLights().size());

    if (const tp::res::ResourcePack* Lighting = BgManager::GetInstance().GetLighting(); Lighting != nullptr)
    {
        tp::gi::GiManager::GetInstance().AddAsset(*Lighting);
    }
}

void BackgroundScene::Update(void)
{
    for (SwitchedMesh& Switched : m_SwitchedMeshes)
    {
        if (Switched.m_SwitchCount != Switched.m_pSource->m_Switches.size())
        {
            Switched.m_SwitchCount = Switched.m_pSource->m_Switches.size();
            Switched.m_pMesh->SetPartVisibility([&Switched](const char* PartName) { return Switched.m_pSource->GetPart(PartName); });
        }
    }

    if (m_GroupsOn != CLightMan::GetInstance().GetGroupsOn())
    {
        CollectLamps();
    }

    CollectSceneLights();
}

void BackgroundScene::Clear(void)
{
    m_SwitchedMeshes.clear();
    m_Meshes.clear();
    m_SpotLights.clear();
    m_ShadowLights.clear();
    m_Lamps.clear();
    m_ShownLamps.clear();
    m_ShownSpotLights.clear();
    m_SceneShadowLights.clear();
    m_Box = {};
    m_LightPasses = 0;
    m_bHasSettled = false;
    tp::gi::GiManager::GetInstance().RemoveAsset();
}

void BackgroundScene::SetLamps(tp::rs::SceneLights& Lights) const noexcept
{
    Lights.m_Lamps = m_ShownLamps;
    Lights.m_SpotLights = m_ShownSpotLights;
}

void BackgroundScene::LightSurfaces(tp::rhi::CommandList& Commands, tp::rs::SceneLights& Lights, const tp::gi::GiSettings& Settings,
                                    const tp::K_MATH::CMatrix& View)
{
    tp::gi::GiManager& Surfaces = tp::gi::GiManager::GetInstance();
    tp::gi::RuntimeManager& Solver = Surfaces.GetRuntime();
    const CLightMan& Sources = CLightMan::GetInstance();

    Solver.SetSettings(Settings);
    Lights.m_GiLightEvaluateScale = Solver.GetLightEvaluateScale();
    Surfaces.RecordTextures(Commands);
    Lights.m_pLightmaps = &Surfaces;
    Lights.m_pLightProbes = Surfaces.GetLightProbes();

    if (!Solver.BeginLights())
    {
        return;
    }

    if (!m_bHasSettled && m_LightPasses != 0 && Solver.HasSettled())
    {
        m_bHasSettled = true;
        capgras::Log("the light between the surfaces has settled after %u passes", m_LightPasses);
    }

    Solver.AddLight(Lights.m_Sun);

    // Lamps with a scene node of their own come before those of the groups.
    for (const tp::gx::SceneSpotLight* Light : m_SpotLights)
    {
        const tp::gx::SpotLightDescription& Source = Light->GetDescription();
        tp::rs::GroupLight Lamp;
        Lamp.m_Position = Source.m_Position;
        Lamp.m_Direction = Source.m_Direction;
        std::copy_n(Source.m_Color, std::size(Lamp.m_Color), Lamp.m_Color);
        Lamp.m_Range = Source.m_Range;
        Lamp.m_Intensity = Source.m_Intensity;
        Lamp.m_InnerAngle = Source.m_InnerAngle;
        Lamp.m_OuterAngle = Source.m_OuterAngle;
        Lamp.m_bIsSpot = true;
        Solver.AddLight(Lamp);
    }

    for (const tp::rs::GroupLight& Lamp : m_Lamps)
    {
        Solver.AddLight(Lamp);
    }

    for (const RectangleLight& Source : Sources.GetRectangleLights())
    {
        if (!Sources.IsGroupOn(Source.m_Group))
        {
            continue;
        }

        tp::gi::RectangleLight Light;
        Light.m_Position = Source.m_Position;
        Light.m_Rotation = Source.m_Rotation;
        std::copy_n(Source.m_Color, std::size(Light.m_Color), Light.m_Color);
        Light.m_Intensity = Source.m_Intensity;
        Light.m_Width = Source.m_Width;
        Light.m_Height = Source.m_Height;
        Solver.AddLight(Light);
    }

    for (const PointLight& Source : Sources.GetBouncedPointLights())
    {
        if (!Sources.IsGroupOn(Source.m_Group))
        {
            continue;
        }

        tp::rs::GroupLight Lamp;
        Lamp.m_Position = Source.m_Position;
        std::copy_n(Source.m_Color, std::size(Lamp.m_Color), Lamp.m_Color);
        Lamp.m_Range = Source.m_Range;
        Lamp.m_Intensity = Source.m_Intensity;
        Solver.AddLight(Lamp);
    }

    Solver.EndLights(View);
    ++m_LightPasses;
}
