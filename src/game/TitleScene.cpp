#include "game/TitleScene.h"

#include <algorithm>
#include <iterator>

#include "game/CTask.h"
#include "game/CTitleTask.h"
#include "game/TitleBG.h"

using snow::TitleBG;

bool TitleScene::Initialize(uint32_t Endings)
{
    CTitleTask& Task = CTitleTask::GetInstance();

    if (m_bInitialized || !TitleBG::GetInstance().IsIdle())
    {
        return false;
    }

    Task.SetEndings(Endings);
    CTaskManager::GetInstance().Register(Task, CTitleTask::kId, false, CTitleTask::kPriority);
    TitleBG::GetInstance().Load();
    m_bInitialized = true;

    return true;
}

void TitleScene::Finalize(void)
{
    if (!m_bInitialized)
    {
        return;
    }

    CTitleTask& Task = CTitleTask::GetInstance();

    if (Task.IsActive())
    {
        CTaskManager::GetInstance().RequestChange(Task, false, 0, true);
    }
    else
    {
        LightManager::GetInstance().Clear();
        TitleBG::GetInstance().Release();
    }

    CTaskManager::GetInstance().Unregister(Task);
    TitleBG::GetInstance().Update();
    m_Meshes.clear();
    m_Light = {};
    m_bInitialized = false;
    m_bCollected = false;
}

bool TitleScene::IsLoading(void) const
{
    return m_bInitialized && !TitleBG::GetInstance().IsReady();
}

void TitleScene::Update(float DeltaSeconds)
{
    if (!m_bInitialized)
    {
        return;
    }

    CTaskManager& Tasks = CTaskManager::GetInstance();
    CTitleTask& Task = CTitleTask::GetInstance();

    // The title's sequence: the task starts when the level is there. The menu that would say it is ready belongs to the UI.
    if (TitleBG::GetInstance().IsReady() && !Task.IsActive())
    {
        Tasks.RequestChange(Task, true, 0, true);
        Task.SetMenuReady();
    }

    // 0x140406210
    Tasks.ApplyRequests();
    Tasks.Update(DeltaSeconds);
    Tasks.LateUpdate(DeltaSeconds);
    TitleBG::GetInstance().Update();

    // 0x140405A80
    Tasks.Draw();
    Tasks.ApplyRequests();

    if (TitleBG::GetInstance().IsReady())
    {
        CollectScene();
    }
}

void TitleScene::CollectScene(void)
{
    const bool IsShown = TitleBG::GetInstance().IsShown();

    // Nothing of the level changes after it is shown, so once is enough.
    if (m_bCollected)
    {
        return;
    }

    m_Meshes.clear();

    for (const std::unique_ptr<BgManager::StaticMesh>& Mesh : BgManager::GetInstance().GetStaticMeshes())
    {
        m_Meshes.push_back({ Mesh->m_Pack->GetName().GetText(), Mesh->m_World, IsShown, Mesh.get() });
    }

    const LightManager& Lights = LightManager::GetInstance();
    const auto IsOn = [&Lights](const auto& Light) { return Lights.IsGroupOn(Light.m_Group); };

    m_Light = {};
    std::copy_if(Lights.GetPointLights().begin(), Lights.GetPointLights().end(), std::back_inserter(m_Light.m_PointLights), IsOn);
    std::copy_if(Lights.GetSpotLights().begin(), Lights.GetSpotLights().end(), std::back_inserter(m_Light.m_SpotLights), IsOn);
    m_bCollected = IsShown;
}
