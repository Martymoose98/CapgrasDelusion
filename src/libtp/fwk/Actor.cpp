#include "libtp/fwk/Actor.h"

namespace tp::fwk
{

Actor::Actor(const ActorSeed& Seed) : m_Node(*this), m_Name(Seed.m_Name), m_Id(Seed.m_Id), m_Group(Seed.m_Group) {}

// 0x14003F610 to 0x14003F950 (read): the same loop nine times.

void Actor::OnStateChanging(void)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnStateChanging();
    }
}

void Actor::OnActiveChanged(bool IsActive)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnActiveChanged(IsActive);
    }
}

void Actor::OnPreUpdate(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnPreUpdate(Frame);
    }
}

void Actor::OnUpdate(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnUpdate(Frame);
    }
}

void Actor::OnPreUpdatePosition(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnPreUpdatePosition(Frame);
    }
}

void Actor::OnUpdatePosition(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnUpdatePosition(Frame);
    }
}

void Actor::OnPostUpdatePosition(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnPostUpdatePosition(Frame);
    }
}

void Actor::OnPostAnimation(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnPostAnimation(Frame);
    }
}

void Actor::OnDrawUpdate(const ActorFrame& Frame)
{
    for (const std::unique_ptr<ActorComponent>& Component : m_Components)
    {
        Component->OnDrawUpdate(Frame);
    }
}

bool Actor::IsParentCreated(void) const noexcept
{
    const Actor* Parent = m_Parent.Get();

    return Parent == nullptr || !Parent->m_bCreating;
}

bool Actor::IsParentActive(void) const noexcept
{
    const Actor* Parent = m_Parent.Get();

    return Parent == nullptr || (!Parent->m_bCreating && !Parent->m_bInactive);
}

/**
 * @brief One step of the middle part of 0x14004F440 (read).
 * @return whether the actor is created and may leave the list.
 */
bool Actor::AdvanceCreation(void)
{
    if (m_State != State::WaitingForParent)
    {
        if (!m_bCreateCalled)
        {
            if (m_Pack && m_Pack->IsLoading())
            {
                return false;
            }

            OnCreate();
            m_bCreateCalled = true;
        }

        bool AreAllCreated = true;

        for (const std::unique_ptr<ActorComponent>& Component : m_Components)
        {
            if (!Component->IsCreated())
            {
                Component->Create();
                AreAllCreated = false;
            }
        }

        if (!AreAllCreated)
        {
            return false;
        }

        m_State = State::WaitingForParent;
    }

    return IsParentCreated();
}

} // namespace tp::fwk
