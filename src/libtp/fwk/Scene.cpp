#include "libtp/fwk/Scene.h"

#include "libtp/fwk/GameLoopTaskManager.h"

namespace tp::fwk
{

bool SceneTask::OnFinalize(void)
{
    if (!OnSceneFinalize())
    {
        return false;
    }

    if (m_pController != nullptr && m_pController->m_pCurrent == this)
    {
        m_pController->m_pCurrent = nullptr;
    }

    return true;
}

void SceneTask::EndScene(void)
{
    if (m_pController != nullptr)
    {
        m_pController->EndCurrentScene();
    }
}

void SceneControllerTask::SetNextScene(SceneFactory Factory)
{
    m_Next.assign(1, Factory);
    EndCurrentScene();
}

void SceneControllerTask::EndCurrentScene(void)
{
    if (m_pCurrent != nullptr)
    {
        GameLoopTaskManager::GetInstance().RequestFinalize(*m_pCurrent);
    }
}

void SceneControllerTask::OnBeginFrame(const FrameInfo&)
{
    if (m_pCurrent != nullptr || m_Next.empty())
    {
        return;
    }

    std::unique_ptr<SceneTask> Scene = m_Next.back()();
    m_Next.pop_back();

    m_pCurrent = Scene.get();
    m_pCurrent->m_pController = this;

    // Retail passes the priority the scene's constructor chose; none that is built chooses one.
    GameLoopTaskManager::GetInstance().Add(std::move(Scene), 0, true, Group::Game);
}

MainSceneController& MainSceneController::GetInstance(void)
{
    static MainSceneController s_Instance;

    return s_Instance;
}

} // namespace tp::fwk
