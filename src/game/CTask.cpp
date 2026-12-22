#include "game/CTask.h"

#include <algorithm>

void CTask::RequestEnd(void)
{
    if (m_bActive)
    {
        CTaskManager::GetInstance().RequestChange(*this, false, 0, false);
    }
}

CTaskManager& CTaskManager::GetInstance(void)
{
    static CTaskManager s_Instance;

    return s_Instance;
}

/** @brief Walks from the end, so the task comes behind those of its own priority. */
void CTaskManager::InsertByPriority(TaskList& List, CTask& Task, int32_t CTask::*Priority)
{
    const auto IsHigher = [&Task, Priority](const CTask* Other) { return Other->*Priority > Task.*Priority; };

    List.insert(std::find_if(List.begin(), List.end(), IsHigher), &Task);
}

bool CTaskManager::Register(CTask& Task, int32_t Id, bool StartsNow, int32_t UpdatePriority, int32_t DrawPriority)
{
    if (std::find(m_UpdateList.begin(), m_UpdateList.end(), &Task) != m_UpdateList.end())
    {
        return false;
    }

    Task.m_Id = Id;
    Task.m_UpdatePriority = UpdatePriority;
    Task.m_DrawPriority = DrawPriority >= 0 ? DrawPriority : UpdatePriority;
    InsertByPriority(m_UpdateList, Task, &CTask::m_UpdatePriority);
    InsertByPriority(m_DrawList, Task, &CTask::m_DrawPriority);
    Task.OnRegister();

    if (StartsNow)
    {
        SetActive(Task, true, 0);
    }

    return true;
}

void CTaskManager::Unregister(CTask& Task) noexcept
{
    std::erase(m_UpdateList, &Task);
    std::erase(m_DrawList, &Task);
}

void CTaskManager::SetActive(CTask& Task, bool IsActive, int32_t Argument)
{
    if (Task.m_bActive == IsActive)
    {
        return;
    }

    Task.m_bActive = IsActive;

    if (IsActive)
    {
        Task.OnStart(Argument);
    }
    else
    {
        Task.OnEnd(Argument);
    }
}

void CTaskManager::RequestChange(CTask& Task, bool Starts, int32_t Argument, bool AtOnce)
{
    if (Task.m_bActive == Starts && Task.m_Request == CTask::Request::None)
    {
        return;
    }

    const CTask::Request Opposite = Starts ? CTask::Request::End : CTask::Request::Start;

    if (Task.m_Request == Opposite)
    {
        Task.m_Request = CTask::Request::None;
        SetActive(Task, !Starts, Task.m_Argument);
    }

    Task.m_Request = Starts ? CTask::Request::Start : CTask::Request::End;
    Task.m_Argument = Argument;

    if (AtOnce)
    {
        Task.m_Request = CTask::Request::None;
        SetActive(Task, Starts, Argument);
    }
}

void CTaskManager::ApplyRequests(void)
{
    for (size_t Index = 0; Index < m_DrawList.size(); ++Index)
    {
        CTask& Task = *m_DrawList[Index];
        Task.m_UpdateWait -= Task.m_UpdateWait > 0 ? 1 : 0;
        Task.m_DrawWait -= Task.m_DrawWait > 0 ? 1 : 0;

        const CTask::Request Asked = Task.m_Request;
        Task.m_Request = CTask::Request::None;

        if (Asked != CTask::Request::None)
        {
            SetActive(Task, Asked == CTask::Request::Start, Task.m_Argument);
        }
    }
}

void CTaskManager::Update(float DeltaSeconds)
{
    for (size_t Index = 0; Index < m_UpdateList.size(); ++Index)
    {
        CTask& Task = *m_UpdateList[Index];

        if (Task.IsUpdated() && Task.m_Held_maybe < 0)
        {
            Task.Update(DeltaSeconds);
        }
    }
}

void CTaskManager::LateUpdate(float DeltaSeconds)
{
    for (size_t Index = 0; Index < m_UpdateList.size(); ++Index)
    {
        CTask& Task = *m_UpdateList[Index];

        if (Task.IsUpdated() && Task.m_Held_maybe < 0)
        {
            Task.LateUpdate(DeltaSeconds);
        }
    }
}

void CTaskManager::Draw(void)
{
    for (size_t Index = 0; Index < m_DrawList.size(); ++Index)
    {
        CTask& Task = *m_DrawList[Index];

        if (Task.IsDrawn() && Task.m_Held_maybe < 0)
        {
            Task.Draw();
        }
    }
}
