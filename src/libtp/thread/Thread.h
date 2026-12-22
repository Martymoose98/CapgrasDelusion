#pragma once

#include <Windows.h>

namespace tp::thread
{

/** @brief A critical section. Lock 0x1407B1770, Unlock 0x1407B17C0 (read; the class name is inferred). */
class Mutex
{
public:
    Mutex(void) noexcept { InitializeCriticalSection(&m_Section); }
    ~Mutex(void) { DeleteCriticalSection(&m_Section); }

    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

    void Lock(void) noexcept { EnterCriticalSection(&m_Section); }
    bool TryLock(void) noexcept { return TryEnterCriticalSection(&m_Section) != FALSE; } // 0x1407B17A0 (inferred from its callers)
    void Unlock(void) noexcept { LeaveCriticalSection(&m_Section); }

private:
    friend class ConditionVariable;

    CRITICAL_SECTION m_Section;
};

/** @brief Wait 0x1407B17D0, NotifyOne 0x1407B1790 (inferred from their callers, as is the class name). */
class ConditionVariable
{
public:
    /** @brief Gives Held up while it waits. It may wake for nothing: test the condition again. */
    void Wait(Mutex& Held) noexcept { SleepConditionVariableCS(&m_Variable, &Held.m_Section, INFINITE); }
    void NotifyOne(void) noexcept { WakeConditionVariable(&m_Variable); }
    void NotifyAll(void) noexcept { WakeAllConditionVariable(&m_Variable); } // ours

private:
    CONDITION_VARIABLE m_Variable = CONDITION_VARIABLE_INIT;
};

/**
 * @brief A named thread. Start 0x1407B1870 with 0x1407B4CD0 and 0x1407B18A0, Join 0x1407B1830 (read; the class name is inferred).
 *
 * Differs from retail on purpose: one handle, closed when the thread is joined. Retail opens a second one and closes neither.
 */
class Thread
{
public:
    using Entry = void (*)(void* Argument);

    Thread(void) = default;
    ~Thread(void) { Join(); }

    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    bool Start(Entry Function, void* Argument, const char* Name);
    void Join(void) noexcept;

private:
    HANDLE m_hThread = nullptr;
};

} // namespace tp::thread
