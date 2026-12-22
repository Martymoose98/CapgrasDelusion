#include "capgras/Log.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <set>

#include <Windows.h>

namespace capgras
{

static constexpr size_t kMaxLine = 1024;
static std::mutex s_LogLock;
static std::set<uint64_t> s_Reported;

static void WriteLine(const char* Line)
{
    printf("%s\n", Line);
    fflush(stdout);

    OutputDebugStringA(Line);
    OutputDebugStringA("\n");
}

void Log(const char* Pattern, ...)
{
    char Line[kMaxLine];
    va_list Arguments;
    va_start(Arguments, Pattern);
    vsnprintf(Line, sizeof(Line), Pattern, Arguments);
    va_end(Arguments);

    const std::lock_guard<std::mutex> Guard(s_LogLock);
    WriteLine(Line);
}

void NotBuilt(uint64_t RetailAddress, const char* What)
{
    const std::lock_guard<std::mutex> Guard(s_LogLock);

    if (!s_Reported.insert(RetailAddress).second)
    {
        return;
    }

    char Line[kMaxLine];
    snprintf(Line, sizeof(Line), "not built yet: 0x%llX %s", RetailAddress, What);
    WriteLine(Line);
}

} // namespace capgras
