#include "libtp/thread/Thread.h"

#include <memory>
#include <string>

#include <process.h>

namespace tp::thread
{

static constexpr unsigned kStackSize = 0x10000; // what 0x1407B1870 asks for: the committed part, not the reserve

struct StartInfo
{
    Thread::Entry m_Function;
    void* m_Argument;
    std::string m_Name;
};

/**
 * @brief The first function of every libtp thread: names the thread, then calls its entry. 0x1407B1960 (read). It leaves the
 * floating-point rounding mode alone, so WinMain's stays on WinMain's thread.
 */
static unsigned __stdcall RunThread(void* Argument)
{
    const std::unique_ptr<StartInfo> Info(static_cast<StartInfo*>(Argument));
    const std::wstring WideName(Info->m_Name.begin(), Info->m_Name.end()); // the names are ASCII

    SetThreadDescription(GetCurrentThread(), WideName.c_str());
    Info->m_Function(Info->m_Argument);

    return 0;
}

bool Thread::Start(Entry Function, void* Argument, const char* Name)
{
    Join();

    // Retail keeps this on the caller's stack and waits until the new thread has read it. Here the thread owns it.
    auto Info = std::make_unique<StartInfo>(StartInfo{ Function, Argument, Name });
    m_hThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, kStackSize, &RunThread, Info.get(), 0, nullptr));

    if (m_hThread == nullptr)
    {
        return false;
    }

    Info.release();

    return true;
}

void Thread::Join(void) noexcept
{
    if (m_hThread != nullptr)
    {
        WaitForSingleObject(m_hThread, INFINITE);
        CloseHandle(m_hThread);
        m_hThread = nullptr;
    }
}

} // namespace tp::thread
