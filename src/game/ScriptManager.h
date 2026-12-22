#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>

#include "game/ScriptState.h"

struct lua_State;

/** @brief A command that scripts can call. Either one that is done at once, or one that is asked in every frame until it says so. */
struct ScriptCommand
{
    /** @brief True: not done yet, ask again in the next frame. */
    using WaitFunction = bool (*)(ScriptCall& Call);
    using Function = void (*)(ScriptCall& Call);

    constexpr ScriptCommand(const char* pName, Function pFunction) noexcept : m_pName(pName), m_pFunction(pFunction) {}
    constexpr ScriptCommand(const char* pName, WaitFunction pWait) noexcept : m_pName(pName), m_pWait(pWait) {}

    const char* m_pName;
    Function m_pFunction = nullptr;
    WaitFunction m_pWait = nullptr;
};

/**
 * @brief One Lua machine, which runs one function of a script at a time as a coroutine: a command that takes time puts it to sleep, and the
 * next frame goes on with it. Class name from RTTI (vtable 0x140BA0380); the functions' names are ours.
 *
 * Ours differs in this: Lua takes its memory from the C runtime and not from the game's heap (0x1403F0690), an error in a script goes into
 * the log (retail overlooks it; the function ends there in both), and a command that is not built yet says so once.
 */
class ScriptManager
{
public:
    ScriptManager(void) = default;
    ~ScriptManager(void) { Close(); }

    ScriptManager(const ScriptManager&) = delete;
    ScriptManager& operator=(const ScriptManager&) = delete;

    /** @brief A new machine, with Lua's mathematics and nothing else of its libraries. 0x1403F02A0 and 0x1403F03A0 (read). */
    bool Open(void);

    /** @brief 0x1403F03E0 (read). */
    void Close(void) noexcept;

    bool IsOpen(void) const noexcept { return m_pLua != nullptr; }

    /** @brief Gives the scripts these commands. They have to stay where they are. 0x1403EFEA0 (read). */
    void Register(std::span<const ScriptCommand> Commands);

    /** @brief Loads a compiled script (or a text) and runs its body, which defines its functions. 0x1403F0350 (read). */
    bool RunChunk(std::span<const uint8_t> Chunk, const char* pName);

    /**
     * @brief Gets a function of the script ready to run. 0x1403F04E0 (read).
     * @return false if the script has none of this name.
     */
    bool Begin(const char* pFunction, const ScriptValues* pArguments = nullptr);

    /**
     * @brief Runs the function until it ends or a command makes it wait. 0x1403EFF30 (read).
     * @param pAnswers gets what the function returned, at its end.
     * @return true while it is not at its end.
     */
    bool Resume(ScriptValues* pAnswers = nullptr);

    bool IsRunning(void) const noexcept { return m_pThread != nullptr; }

    /** @brief How often the scripts called a command, and whether there is one. Ours. */
    struct Usage
    {
        uint32_t m_Calls = 0;
        bool m_bIsBuilt = false;
    };

    const std::map<std::string, Usage, std::less<>>& GetUsage(void) const noexcept { return m_Usage; }

    /** @brief Gets every command before it runs, with its arguments. Ours, to look at a script. */
    using TraceFunction = void (*)(const char* pName, ScriptCall& Call);

    static void SetTrace(TraceFunction pTrace) noexcept { s_pTrace = pTrace; }

private:
    static int CallCommand(lua_State* pLua);
    static int CallMissing(lua_State* pLua);
    static int FindMissing(lua_State* pLua);

    uint32_t PrepareCall(lua_State* pLua, const char* pName, bool IsBuilt);
    void ReadArguments(lua_State* pLua);
    void EndThread(void) noexcept;

    static inline TraceFunction s_pTrace = nullptr;

    lua_State* m_pLua = nullptr;                    // +0x0C8
    lua_State* m_pThread = nullptr;                 // +0x0D0: the function that runs
    ScriptCall m_Call;                              // +0x0D8
    ScriptCommand::WaitFunction m_pWait = nullptr;  // +0x1700: the command it waits for
    std::map<std::string, Usage, std::less<>> m_Usage;
};
