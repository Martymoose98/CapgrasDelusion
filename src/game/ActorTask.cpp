#include "game/ActorTask.h"

#include "libtp/fwk/ActorManager.h"

using tp::fwk::ActorManager;
using tp::fwk::FrameInfo;

static constexpr const char* kGroupNames[] = {
    "default", "stage",   "player", "player_gimmick", "enemy",             "enemy_gimmick",
    "bullet",  "gimmick", "demo",   "dropitem_sync",  "dropitem_not_sync",
};

bool ActorTask::OnInitialize(State)
{
    ActorManager::GetInstance().Initialize(kGroupNames);

    return true;
}

bool ActorTask::OnFinalize(void)
{
    ActorManager::GetInstance().Finalize();

    return true;
}

void ActorTask::OnPreUpdate(const FrameInfo& Frame)
{
    ActorManager& Actors = ActorManager::GetInstance();
    Actors.CreateUpdate();
    Actors.PreUpdate(Frame);
}

void ActorTask::OnUpdate(const FrameInfo& Frame)
{
    ActorManager& Actors = ActorManager::GetInstance();
    Actors.Update(Frame);
    Actors.PreUpdatePosition(Frame);
    Actors.UpdatePosition(Frame);
    Actors.UpdateLocators();
    Actors.PostUpdatePosition(Frame);
}

void ActorTask::OnPostUpdate(const FrameInfo& Frame)
{
    ActorManager::GetInstance().PostAnimation(Frame);
}

void ActorTask::OnDrawUpdate(const FrameInfo& Frame)
{
    ActorManager::GetInstance().DrawUpdate(Frame);
}

/** @brief Retail leaves this out in a frame whose first byte is set; nothing sets one yet. */
void ActorTask::OnEndFrame(const FrameInfo&)
{
    ActorManager::GetInstance().DestroyUpdate();
}
