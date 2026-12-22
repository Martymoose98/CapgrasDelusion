#pragma once

#include <concepts>
#include <cstdint>
#include <memory>
#include <utility>

#include "game/StateMessages.h"

/**
 * @brief Something that an actor does for a while. Class name from RTTI (CState<CActorVehicle>): 22 kinds are there for people and 70 for
 * a common enemy. The five functions are its slots 1 to 5, read where 0x14019B090 and 0x14019D2B0 call them.
 */
template <typename Actor>
class CState
{
public:
    explicit CState(int32_t Priority = 0) noexcept : m_Priority(Priority) {}
    virtual ~CState(void) = default;

    CState(const CState&) = delete;
    CState& operator=(const CState&) = delete;

    virtual void Enter(Actor& /*Who*/) {}
    virtual void Exit(Actor& /*Who*/) {}

    /** @brief A frame. @return whether it is over: it stays until another one comes, and goes on being asked */
    virtual bool Execute(Actor& Who, float Seconds) = 0;

    virtual void LastUpdate(Actor& /*Who*/) {}

    /** @return whether the message was for it */
    virtual bool HandleMessage(Actor& /*Who*/, const StateMessage& /*Message*/) { return false; }

    int32_t GetPriority(void) const noexcept { return m_Priority; }

    /** @brief For how many seconds it has been on. */
    float GetTime(void) const noexcept { return m_Time; }
    void AddTime(float Seconds) noexcept { m_Time += Seconds; }

private:
    int32_t m_Priority;  // +0x08
    float m_Time = 0.0f; // +0x0C
};

/**
 * @brief The state that is on, the one before it, the one that comes next, and one that is always there beside them. Class name from RTTI
 * (vtable 0x140B133C0). The next one takes over at the end of the frame.
 */
template <typename Actor>
class CStateMachine
{
public:
    using State = CState<Actor>;

    explicit CStateMachine(Actor& Owner) noexcept : m_Owner(Owner) {}

    /**
     * @brief Asks for a state for the next frame. 0x1401C16F0 (read) and its like. One that is waiting already gives way, unless it is more
     * urgent: then the new one never comes, but can still be written to.
     */
    template <std::derived_from<State> New, typename... Arguments>
    New& Change(Arguments&&... Given)
    {
        auto pNew = std::make_unique<New>(std::forward<Arguments>(Given)...);
        New& Result = *pNew;
        const bool IsRefused = m_pNext != nullptr && pNew->GetPriority() < m_pNext->GetPriority();
        (IsRefused ? m_pRefused : m_pNext) = std::move(pNew);

        return Result;
    }

    /** @brief A state at once. In 0x1401EE540 (read). */
    void SetCurrent(std::unique_ptr<State> pState)
    {
        Leave(m_pCurrent);
        m_pNext.reset();
        m_pCurrent = std::move(pState);
        m_bIsOver = false;

        if (m_pCurrent != nullptr)
        {
            m_pCurrent->Enter(m_Owner);
        }
    }

    /** @brief The one that is there beside the others. In 0x1401EE540 (read). */
    void SetGlobal(std::unique_ptr<State> pState)
    {
        Leave(m_pGlobal);
        m_pGlobal = std::move(pState);
        m_bIsGlobalOver = false;

        if (m_pGlobal != nullptr)
        {
            m_pGlobal->Enter(m_Owner);
        }
    }

    /** @brief Nothing is on any more, and nothing comes. 0x140194F20 (read). */
    void Stop(void)
    {
        if (m_pCurrent != nullptr)
        {
            m_pCurrent->Exit(m_Owner);
            m_pBefore = std::move(m_pCurrent);
        }

        m_pNext.reset();
        m_bIsOver = false;
    }

    /** @brief In 0x14019B090 (read). */
    void Execute(float Seconds)
    {
        if (m_pGlobal != nullptr)
        {
            m_bIsGlobalOver = m_pGlobal->Execute(m_Owner, Seconds);
        }

        if (m_pCurrent != nullptr)
        {
            m_bIsOver = m_pCurrent->Execute(m_Owner, Seconds);
        }
    }

    /** @brief The end of a frame, when the next state comes. 0x14019D2B0 (read). */
    void LastUpdate(float Seconds)
    {
        if (m_pGlobal != nullptr)
        {
            m_pGlobal->LastUpdate(m_Owner);
            m_pGlobal->AddTime(Seconds);
        }

        if (m_pCurrent != nullptr)
        {
            m_pCurrent->LastUpdate(m_Owner);
            m_pCurrent->AddTime(Seconds);
        }

        if (m_bIsGlobalOver)
        {
            Leave(m_pGlobal);
            m_bIsGlobalOver = false;
        }

        if (m_pNext == nullptr)
        {
            return;
        }

        if (m_pCurrent != nullptr)
        {
            m_pCurrent->Exit(m_Owner);
        }

        m_pBefore = std::exchange(m_pCurrent, std::move(m_pNext));
        m_bIsOver = false;
        m_pCurrent->Enter(m_Owner);
    }

    /** @brief First for the state that is on, then for the one beside it. 0x1401EE3A0 (read). */
    bool HandleMessage(const StateMessage& Message)
    {
        return (m_pCurrent != nullptr && m_pCurrent->HandleMessage(m_Owner, Message)) ||
               (m_pGlobal != nullptr && m_pGlobal->HandleMessage(m_Owner, Message));
    }

    State* GetCurrent(void) const noexcept { return m_pCurrent.get(); }

    /** @brief Whether nothing is left to do: no state, or one that is over, and none that comes. In 0x1401A69A0 (read). */
    bool IsDone(void) const noexcept { return m_pNext == nullptr && (m_pCurrent == nullptr || m_bIsOver); }

private:
    void Leave(std::unique_ptr<State>& pState)
    {
        if (pState != nullptr)
        {
            pState->Exit(m_Owner);
            pState.reset();
        }
    }

    Actor& m_Owner;                    // +0x08
    std::unique_ptr<State> m_pCurrent; // +0x10
    std::unique_ptr<State> m_pBefore;  // +0x18
    std::unique_ptr<State> m_pNext;    // +0x20
    std::unique_ptr<State> m_pRefused; // +0x28
    std::unique_ptr<State> m_pGlobal;  // +0x38
    bool m_bIsOver = false;            // +0x34
    bool m_bIsGlobalOver = false;      // +0x40
};
