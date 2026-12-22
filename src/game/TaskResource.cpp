#include "game/TaskResource.h"

#include "libtp/fwk/ResourceManager.h"

bool TaskResource::OnInitialize(State)
{
    tp::fwk::ResourceManager::GetInstance().Initialize();

    return true;
}

void TaskResource::OnEndFrame(const tp::fwk::FrameInfo&)
{
    tp::fwk::ResourceManager::GetInstance().Update();
}
