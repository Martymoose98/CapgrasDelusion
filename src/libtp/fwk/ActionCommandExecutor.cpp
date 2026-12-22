#include "libtp/fwk/ActionCommandExecutor.h"

#include <array>
#include <cstdio>
#include <utility>

#include "capgras/Log.h"
#include "libtp/fnd/Hash.h"

namespace tp::fwk
{

void ActionCommandExecutorBase::RemoveFiles(void) noexcept
{
    Stop();
    m_Files.clear();
}

const ActionCommandList* ActionCommandExecutorBase::Find(uint32_t Hash) const noexcept
{
    for (const ResActionCommand* const pFile : m_Files)
    {
        if (const ActionCommandList* const pList = pFile->Find(Hash))
        {
            return pList;
        }
    }

    return nullptr;
}

bool ActionCommandExecutorBase::Play(const char* Name)
{
    const ActionCommandList* const pList = Find(fnd::HashText(Name));

    if (pList == nullptr)
    {
        return false;
    }

    Stop();
    m_Stack.push_back({ pList });
    Update(0.0f);

    return true;
}

void ActionCommandExecutorBase::Stop(void) noexcept
{
    m_Stack.clear();
    m_bHasCalled = false;
}

const char* ActionCommandExecutorBase::GetListName(void) const noexcept
{
    return m_Stack.empty() ? nullptr : m_Stack.back().m_pList->m_Name.m_Text.Get();
}

void ActionCommandExecutorBase::Call(uint32_t Hash)
{
    const ActionCommandList* const pList = Find(Hash);

    if (pList != nullptr && m_Stack.size() < kMaxDepth)
    {
        m_Stack.push_back({ pList });
        m_bHasCalled = true;
    }
}

void ActionCommandExecutorBase::Call(const char* Name)
{
    if (Name != nullptr && *Name != '\0')
    {
        Call(fnd::HashText(Name));
    }
}

void ActionCommandExecutorBase::Wait(void) noexcept
{
    if (!m_Stack.empty())
    {
        m_Stack.back().m_bWaits = true;
    }
}

void ActionCommandExecutorBase::WaitFor(float Seconds) noexcept
{
    if (m_Stack.empty())
    {
        return;
    }

    Entry& Current = m_Stack.back();

    if (!Current.m_bHasWaited)
    {
        Current.m_WaitEnd = Current.m_Time + Seconds;
    }

    Current.m_bWaits = Current.m_Time < Current.m_WaitEnd;
}

void ActionCommandExecutorBase::Restart(void) noexcept
{
    if (!m_Stack.empty())
    {
        m_Stack.back().m_Next = kNotBegun;
        m_Stack.back().m_Time = 0.0f;
    }
}

void ActionCommandExecutorBase::CarryOut(const ActionCommand& Command)
{
    if (Command.m_Type < m_Handlers.size() && m_Handlers[Command.m_Type] != nullptr)
    {
        m_Handlers[Command.m_Type](*this, Command);

        return;
    }

    // Ours: retail has a handler for every type.
    static constexpr uint32_t kTypes = 256;
    static std::array<bool, kTypes> s_IsSaid = {};

    if (bool& IsSaid = s_IsSaid[Command.m_Type % kTypes]; !std::exchange(IsSaid, true))
    {
        capgras::Log("not built yet: the action command of type %u", Command.m_Type);
    }
}

bool ActionCommandExecutorBase::Update(float Seconds)
{
    static constexpr uint32_t kMostLists = 256; // in one step

    for (uint32_t Lists = 0; !m_Stack.empty(); ++Lists)
    {
        // Ours: where the command is missing that waits, a list that begins again and calls others would never let go.
        if (Lists == kMostLists)
        {
            const char* const pOuter = m_Stack.front().m_pList->m_Name.m_Text.Get();
            const char* const pInner = GetListName();
            capgras::Log("the action %s goes round and never waits, in %s", pOuter != nullptr ? pOuter : "?",
                         pInner != nullptr ? pInner : "?");

            return false;
        }

        // A handler that calls another list may move the entries, so they are asked for by number.
        const size_t Depth = m_Stack.size() - 1;
        const ActionCommandList& List = *m_Stack[Depth].m_pList;
        const int32_t Count = static_cast<int32_t>(List.m_Count);

        if (m_Stack[Depth].m_Next == kNotBegun)
        {
            m_Stack[Depth].m_Next = 0;
        }

        // As in retail, a list that had called another one gets the step a second time when that one ends within it.
        m_Stack[Depth].m_Time += Seconds;

        // A list that begins again and again gets this far in one step.
        for (int32_t Left = 2 * Count; m_Stack[Depth].m_Next < Count; --Left)
        {
            if (Left <= 0)
            {
                return false;
            }

            m_Stack[Depth].m_bHasWaited = m_Stack[Depth].m_bWaits;
            m_Stack[Depth].m_bWaits = false;
            CarryOut(*List.m_Commands.Get()[m_Stack[Depth].m_Next].Get());

            if (m_Stack[Depth].m_bWaits)
            {
                return false;
            }

            ++m_Stack[Depth].m_Next;

            if (m_bHasCalled)
            {
                break;
            }
        }

        if (m_bHasCalled)
        {
            m_bHasCalled = false;
            continue;
        }

        if (List.m_WhenOver.m_Text.Get() != nullptr)
        {
            capgras::NotBuilt(0x14004DC70, "a list of commands for the end of another; none in the game's files has one");
        }

        m_Stack.pop_back();
    }

    return true;
}

} // namespace tp::fwk
