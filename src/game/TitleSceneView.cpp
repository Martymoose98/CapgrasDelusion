#include "game/TitleSceneView.h"

#include <span>
#include <utility>

#include "capgras/Log.h"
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
    m_EffectMeshes.clear();
    m_Background.Clear();
    m_Renderer.Finalize();
    m_bCollected = false;
    m_pScene = nullptr;
}

void TitleSceneView::CollectEffect(void)
{
    for (const EffectModel& Model : m_pScene->GetEffectModels())
    {
        auto Mesh = std::make_unique<SceneMesh>();
        const bool CanBeDrawn = Mesh->Initialize(GxRenderSystem::GetInstance().GetDevice(), *Model.m_pMeshPack, { &Model.m_World, 1 },
                                                 SceneMesh::Kind::Placed);
        m_EffectMeshes.push_back(CanBeDrawn ? std::move(Mesh) : nullptr);
    }
}

std::vector<const SceneMesh*> TitleSceneView::Update(void)
{
    std::vector<const SceneMesh*> Seen;
    m_Background.Update();

    for (const std::unique_ptr<SceneMesh>& Mesh : m_Background.GetMeshes())
    {
        Seen.push_back(Mesh.get());
    }

    if (m_EffectMeshes.empty())
    {
        CollectEffect();
    }

    const std::span<const EffectModel> Models = m_pScene->GetEffectModels();

    for (size_t Index = 0; Index < m_EffectMeshes.size(); ++Index)
    {
        if (m_EffectMeshes[Index] != nullptr && Models[Index].m_bVisible)
        {
            m_EffectMeshes[Index]->SetWorld(Models[Index].m_World);
            Seen.push_back(m_EffectMeshes[Index].get());
        }
    }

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
    const std::vector<const SceneMesh*> Meshes = Update();

    if (m_Renderer.Record(Commands, Meshes, Lights, Seen, Seconds, DeltaSeconds, Width, Height))
    {
        m_Renderer.RecordOutput(Commands, GxRenderSystem::GetInstance().GetBackBufferTargets(), Width, Height);
    }
}
