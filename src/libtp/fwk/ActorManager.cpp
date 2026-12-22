#include "libtp/fwk/ActorManager.h"

#include <algorithm>

#include "capgras/Log.h"
#include "libtp/fnd/Hash.h"

namespace tp::fwk
{

using State = Actor::State;

ActorManager& ActorManager::GetInstance(void)
{
    static ActorManager s_Instance;

    return s_Instance;
}

void ActorManager::Initialize(std::span<const char* const> GroupNames)
{
    m_Groups.resize(GroupNames.size());

    for (size_t Index = 0; Index < GroupNames.size(); ++Index)
    {
        m_Groups[Index].m_Name.Set(GroupNames[Index]);
    }
}

void ActorManager::Finalize(void)
{
    m_New.clear();
    m_Creating.clear();
    m_Requests.clear();
    m_Destroyed.clear();
    m_Groups.clear();
    m_Actors.clear();
}

void ActorManager::RegisterClass(const char* Name, ActorFactory Factory)
{
    m_Factories[fnd::HashText(Name)] = Factory;
}

Actor::Handle ActorManager::Create(const char* ClassName, const ActorSeed& Seed, bool StartsActive)
{
    const auto Found = m_Factories.find(fnd::HashText(ClassName));

    return Found != m_Factories.end() ? Add(Found->second(Seed), StartsActive) : Actor::Handle();
}

Actor::Handle ActorManager::Add(std::unique_ptr<Actor> NewActor, bool StartsActive)
{
    if (NewActor == nullptr || NewActor->m_Group >= m_Groups.size())
    {
        return {};
    }

    NewActor->m_bCreating = true;
    NewActor->m_Request = StartsActive ? State::Active : State::Inactive;
    m_New.push_back(NewActor.get());
    m_Actors.push_back(std::move(NewActor));

    return m_Actors.back()->GetHandle();
}

/** @brief An actor that is still being created comes to the list by itself when it is done. */
void ActorManager::SetRequest(Actor& Target, State Request)
{
    const bool IsCreated = Target.m_State != State::None && Target.m_State != State::WaitingForParent;

    if (Target.m_State == State::Destroyed)
    {
        return;
    }

    Target.m_Request = Request;
    std::erase(m_Groups[Target.m_Group].m_Changing, &Target); // retail's node is in one list at a time

    if (IsCreated && std::find(m_Requests.begin(), m_Requests.end(), &Target) == m_Requests.end())
    {
        m_Requests.push_back(&Target);
    }
}

void ActorManager::CreateUpdate(void)
{
    // By index: an actor may add others from inside these calls.
    for (size_t Index = 0; Index < m_New.size(); ++Index)
    {
        m_New[Index]->OnCreateStart();
    }

    m_Creating.insert(m_Creating.end(), m_New.begin(), m_New.end());
    m_New.clear();

    for (size_t Index = 0; Index < m_Creating.size();)
    {
        Actor& Current = *m_Creating[Index];

        if (!Current.AdvanceCreation())
        {
            ++Index;
            continue;
        }

        m_Creating.erase(m_Creating.begin() + static_cast<ptrdiff_t>(Index));
        Current.m_State = State::Created;
        Current.m_bCreating = false;
        m_Requests.push_back(&Current);
    }

    StartRequests();

    for (Group& Changed : m_Groups)
    {
        FinishRequests(Changed);
    }
}

/** @brief Tells the actors that something will change and sorts them into their groups. */
void ActorManager::StartRequests(void)
{
    ActorList Asked;
    Asked.swap(m_Requests);

    for (Actor* Current : Asked)
    {
        ActorList& Changing = m_Groups[Current->m_Group].m_Changing;

        switch (Current->m_Request)
        {
        case State::Active:
            if (!Current->IsParentActive())
            {
                m_Requests.push_back(Current); // retail's debug text calls this "cancel", but the actor asks again in the next frame
                break;
            }

            Current->OnStateChanging();
            Changing.push_back(Current);
            Current->m_bInactive = false;
            break;

        case State::Inactive:
            Current->OnStateChanging();
            Changing.push_back(Current);
            Current->m_bInactive = true;
            break;

        case State::Destroyed:
            Current->OnStateChanging();
            Current->m_bCreating = true;
            Current->m_State = State::Destroyed;
            Current->m_Request = State::None;
            m_Destroyed.push_back(Current);
            break;

        default:
            break;
        }
    }
}

void ActorManager::FinishRequests(Group& Changed)
{
    ActorList Asked;
    Asked.swap(Changed.m_Changing);

    for (Actor* Current : Asked)
    {
        const bool IsActive = Current->m_Request == State::Active;

        if (IsActive && !Current->IsParentActive())
        {
            Changed.m_Changing.push_back(Current);
            continue;
        }

        // Retail's node can be in one of the two lists only.
        std::erase(Changed.m_Active, Current);
        std::erase(Changed.m_Inactive, Current);
        (IsActive ? Changed.m_Active : Changed.m_Inactive).push_back(Current);

        // Retail clears the request after the call; before it, one that is made inside the call is not lost.
        Current->m_State = Current->m_Request;
        Current->m_Request = State::None;
        Current->m_bInactive = !IsActive;
        Current->OnActiveChanged(IsActive);
    }
}

void ActorManager::Forget(Actor& Target) noexcept
{
    Group& Own = m_Groups[Target.m_Group];

    for (ActorList* List : { &m_New, &m_Creating, &m_Requests, &Own.m_Active, &Own.m_Inactive, &Own.m_Changing })
    {
        std::erase(*List, &Target);
    }
}

void ActorManager::DestroyUpdate(void)
{
    ActorList Gone;
    Gone.swap(m_Destroyed);

    for (Actor* Current : Gone)
    {
        Forget(*Current);
        std::erase_if(m_Actors, [Current](const std::unique_ptr<Actor>& Owned) { return Owned.get() == Current; });
    }
}

void ActorManager::ForEachActive(Phase Function, const FrameInfo& Frame)
{
    for (Group& Current : m_Groups)
    {
        for (size_t Index = 0; Index < Current.m_Active.size(); ++Index)
        {
            Actor& Target = *Current.m_Active[Index];
            const ActorFrame Own = { Frame, Frame.m_DeltaSeconds * Target.m_TimeScale };

            (Target.*Function)(Own);
        }
    }
}

void ActorManager::UpdateLocators(void)
{
    if (!m_Actors.empty())
    {
        capgras::NotBuilt(0x140050CB0, "Actor::UpdateLocator: tp::fwk::ActorLocator, the places of libtp's actors");
    }
}

} // namespace tp::fwk
