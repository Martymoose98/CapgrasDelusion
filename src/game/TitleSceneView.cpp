#include "game/TitleSceneView.h"

#include <memory>

#include "capgras/Log.h"
#include "game/SnowEffectMan.h"
#include "game/StageEnvironmentManager.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxRenderSystem;
using tp::gx::SceneMesh;

bool TitleSceneView::Initialize(const TitleScene& Scene)
{
    m_pScene = &Scene;
    StageEnvironmentManager::GetInstance().LoadFiles();

    return m_Renderer.Initialize(GxRenderSystem::GetInstance().GetDevice());
}

bool TitleSceneView::IsLoading(void) const
{
    return m_pScene != nullptr && (m_pScene->IsLoading() || StageEnvironmentManager::GetInstance().IsLoading());
}

void TitleSceneView::Finalize(void)
{
    m_EffectMeshes.Clear();
    m_Background.Clear();
    m_Renderer.Finalize();
    m_bCollected = false;
    m_pScene = nullptr;
}

std::vector<SceneMesh*> TitleSceneView::Update(const tp::rs::SceneCamera& Camera, float Aspect, float Seconds)
{
    std::vector<SceneMesh*> Seen;
    m_Background.Update();

    for (const std::unique_ptr<SceneMesh>& Mesh : m_Background.GetMeshes())
    {
        Seen.push_back(Mesh.get());
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    Effects.Draw(Camera, Aspect);
    m_Renderer.SetEffects(&Effects.GetDrawLists(), &Effects.GetTextures());
    m_EffectMeshes.Update(Effects, Seconds, Seen);

    return Seen;
}

void TitleSceneView::Record(tp::rhi::CommandList& Commands, float Seconds, uint32_t Width, uint32_t Height)
{
    if (m_pScene == nullptr || !m_pScene->IsShown())
    {
        return;
    }

    if (!m_bCollected)
    {
        if (!StageEnvironmentManager::GetInstance().SetStage(StageId::Title))
        {
            capgras::Log("the title's scene has no surroundings");
        }

        m_Background.Collect();
        m_LastSeconds = Seconds;
        m_bCollected = true;
    }

    const float DeltaSeconds = Seconds - m_LastSeconds;
    m_LastSeconds = Seconds;

    StageEnvironmentManager::GetInstance().Update(DeltaSeconds);
    m_Surroundings.Update(m_Renderer, DeltaSeconds);

    tp::rs::SceneLights Lights;
    m_Surroundings.SetLights(Lights);
    m_Background.SetLamps(Lights);

    const CameraState& Camera = m_pScene->GetCamera();
    const tp::rs::SceneCamera Seen = { Camera.m_View, Camera.m_VerticalFieldOfView, Camera.m_Near, Camera.m_Far };
    const std::vector<SceneMesh*> Meshes = Update(Seen, static_cast<float>(Width) / static_cast<float>(Height), Seconds);
    SnowEffectMan::GetInstance().AddLamps(Lights);

    if (m_Renderer.Record(Commands, Meshes, Lights, Seen, Seconds, DeltaSeconds, Width, Height))
    {
        m_Renderer.RecordOutput(Commands, GxRenderSystem::GetInstance().GetBackBufferTargets(), Width, Height);
    }
}
