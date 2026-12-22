#include "MapLoadTask.h"

#include <algorithm>
#include <utility>

#include "capgras/Log.h"
#include "game/BgManager.h"
#include "game/CGameTask.h"
#include "game/CLightMan.h"
#include "game/EnvironmentAreas.h"

MapLoadTask::MapLoadTask(std::vector<std::string> MapNames) : m_MapNames(std::move(MapNames)) {}

void MapLoadTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    CGameTask& Game = CGameTask::GetInstance();
    m_Seconds += Frame.m_DeltaSeconds;

    if (Game.HasFailed())
    {
        m_bHasFailed = true;
        m_bIsDone = true;
        return;
    }

    if (Game.IsMapRunning())
    {
        Report();
        Game.RequestMapEnd();
    }
    else if (Game.GetMapName()[0] == '\0' && Game.GetStep() <= CGameTask::Step::MapNamed)
    {
        if (m_Next == m_MapNames.size())
        {
            m_bIsDone = true;
            return;
        }

        m_Seconds = 0.0f;
        Game.LoadMap(m_MapNames[m_Next++].c_str());
    }

    Game.Update(Frame.m_DeltaSeconds);
}

void MapLoadTask::Report(void) const
{
    const BgManager& Background = BgManager::GetInstance();
    const CLightMan& Lights = CLightMan::GetInstance();
    size_t Instances = 0;

    for (const auto& [Hash, Mesh] : Background.GetInstancedMeshes())
    {
        Instances += Mesh.m_Instances.size();
    }

    const auto IsMissing = [](const auto& Mesh) { return !Mesh->m_Pack->IsReady(); };
    const auto Meshes = Background.GetStaticMeshes();

    capgras::Log("%s, %.1f s: %zu meshes and %zu places of %zu more, %lld missing; "
                 "lights: %zu rectangles, %zu points, %zu spots, %zu bounced; %zu areas, %zu clip boxes, %zu sky lights, %zu ladders",
                 CGameTask::GetInstance().GetMapName(), m_Seconds, Meshes.size(), Instances, Background.GetInstancedMeshes().size(),
                 static_cast<long long>(std::count_if(Meshes.begin(), Meshes.end(), IsMissing)), Lights.GetRectangleLights().size(),
                 Lights.GetPointLights().size(), Lights.GetSpotLights().size(), Lights.GetBouncedPointLights().size(),
                 EnvironmentAreas::GetInstance().GetAreas().size(), Background.GetClipBoxes().size(), Background.GetLocalSkyLights().size(),
                 Background.MakeLadders().size());
}
