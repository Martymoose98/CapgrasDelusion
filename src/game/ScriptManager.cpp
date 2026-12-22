#include "game/ScriptManager.h"

#include <algorithm>

extern "C"
{
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include "capgras/Log.h"

static constexpr char kCommandMark = '_'; // every command's name starts with it, and no function of a script's own (measured)

static void PushValue(lua_State* pLua, ScriptValue& Value)
{
    switch (Value.m_Kind)
    {
    case ScriptValue::Kind::Text:
        lua_pushstring(pLua, Value.GetText());
        break;

    case ScriptValue::Kind::Pointer:
        lua_pushlightuserdata(pLua, Value.m_pPointer);
        break;

    case ScriptValue::Kind::Number:
        lua_pushnumber(pLua, Value.m_Number);
        break;

    case ScriptValue::Kind::Int:
        lua_pushnumber(pLua, Value.m_Int);
        break;

    default:
        lua_pushnil(pLua); // retail leaves it out, so the values behind it move up
        break;
    }
}

static void ReadValue(lua_State* pLua, int32_t Index, ScriptValue& Value)
{
    if (lua_isnumber(pLua, Index))
    {
        Value.SetNumber(lua_tonumber(pLua, Index));
    }
    else if (lua_isstring(pLua, Index))
    {
        Value.Set(lua_tostring(pLua, Index));
    }
    else if (lua_type(pLua, Index) == LUA_TLIGHTUSERDATA)
    {
        Value.SetPointer(lua_touserdata(pLua, Index));
    }
    else
    {
        Value = {}; // retail keeps what an earlier call left there
    }
}

bool ScriptManager::Open(void)
{
    Close();
    m_pLua = lua_open();

    if (m_pLua == nullptr)
    {
        return false;
    }

    luaopen_math(m_pLua);

    // Ours: a name that nobody defined comes to FindMissing.
    lua_newtable(m_pLua);
    lua_pushliteral(m_pLua, "__index");
    lua_pushlightuserdata(m_pLua, this);
    lua_pushcclosure(m_pLua, &ScriptManager::FindMissing, 1);
    lua_rawset(m_pLua, -3);
    lua_setmetatable(m_pLua, LUA_GLOBALSINDEX);
    lua_settop(m_pLua, 0);

    return true;
}

void ScriptManager::Close(void) noexcept
{
    if (m_pLua != nullptr)
    {
        lua_close(m_pLua);
    }

    m_pLua = nullptr;
    m_pThread = nullptr;
    m_pWait = nullptr;
    m_Call = {};
}

/** @brief Retail has a small function of its own for each command, which hands the real one to 0x1403EFD80 or 0x1403EFD00. */
void ScriptManager::Register(std::span<const ScriptCommand> Commands)
{
    for (const ScriptCommand& Command : Commands)
    {
        lua_pushstring(m_pLua, Command.m_pName);
        lua_pushlightuserdata(m_pLua, this);
        lua_pushlightuserdata(m_pLua, const_cast<ScriptCommand*>(&Command));
        lua_pushcclosure(m_pLua, &ScriptManager::CallCommand, 2);
        lua_rawset(m_pLua, LUA_GLOBALSINDEX);
    }
}

bool ScriptManager::RunChunk(std::span<const uint8_t> Chunk, const char* pName)
{
    if (m_pLua == nullptr)
    {
        return false;
    }

    const bool HasRun = luaL_loadbuffer(m_pLua, reinterpret_cast<const char*>(Chunk.data()), Chunk.size(), pName) == 0
                        && lua_pcall(m_pLua, 0, 0, 0) == 0;

    if (!HasRun)
    {
        capgras::Log("script %s: %s", pName, lua_tostring(m_pLua, -1));
        lua_settop(m_pLua, 0);
    }

    return HasRun;
}

bool ScriptManager::Begin(const char* pFunction, const ScriptValues* pArguments)
{
    if (m_pLua == nullptr)
    {
        return false;
    }

    m_pThread = lua_newthread(m_pLua);
    lua_pushstring(m_pThread, pFunction);
    lua_rawget(m_pThread, LUA_GLOBALSINDEX);

    if (!lua_isfunction(m_pThread, -1))
    {
        EndThread();
        return false;
    }

    m_Call = {};
    m_pWait = nullptr;

    if (pArguments != nullptr)
    {
        m_Call.m_Arguments = *pArguments;
    }

    for (int32_t Index = 0; Index < m_Call.m_Arguments.m_Count; ++Index)
    {
        PushValue(m_pThread, m_Call.m_Arguments[Index]);
    }

    return true;
}

bool ScriptManager::Resume(ScriptValues* pAnswers)
{
    if (m_pThread == nullptr)
    {
        return false;
    }

    int32_t ArgumentCount = m_pWait == nullptr ? m_Call.m_Arguments.m_Count : 0;

    do
    {
        if (m_pWait != nullptr && m_pWait(m_Call))
        {
            return true;
        }

        m_pWait = nullptr;
        m_Call.m_State.m_Step = ScriptState::kStart;

        if (lua_resume(m_pThread, ArgumentCount) != 0)
        {
            capgras::Log("script: %s", lua_tostring(m_pThread, -1));
            lua_settop(m_pThread, 0);
        }

        // Retail gives it as many values as the command had arguments. No script takes anything from a command that waits (measured).
        ArgumentCount = 0;
    }
    while (m_pWait != nullptr);

    if (pAnswers != nullptr)
    {
        pAnswers->Clear();
        pAnswers->m_Count = std::min(lua_gettop(m_pThread), static_cast<int>(ScriptValues::kCapacity));

        for (int32_t Index = 0; Index < pAnswers->m_Count; ++Index)
        {
            ReadValue(m_pThread, Index + 1, (*pAnswers)[Index]);
        }
    }

    EndThread();

    return false;
}

/** @brief The machine's own stack holds the coroutine; without it Lua may clean it away. */
void ScriptManager::EndThread(void) noexcept
{
    m_pThread = nullptr;
    lua_settop(m_pLua, 0);
}

/** @brief Reads the arguments and counts the call. */
uint32_t ScriptManager::PrepareCall(lua_State* pLua, const char* pName, bool IsBuilt)
{
    ReadArguments(pLua);

    if (s_pTrace != nullptr)
    {
        s_pTrace(pName, m_Call);
    }

    auto Found = m_Usage.find(pName);

    if (Found == m_Usage.end())
    {
        Found = m_Usage.emplace(pName, Usage{ 0, IsBuilt }).first;
    }

    return ++Found->second.m_Calls;
}

/** @brief 0x1403F01A0 (read). */
void ScriptManager::ReadArguments(lua_State* pLua)
{
    ScriptValues& Arguments = m_Call.m_Arguments;
    Arguments.m_Count = std::min(lua_gettop(pLua), static_cast<int>(ScriptValues::kCapacity));

    for (size_t Index = 0; Index < ScriptValues::kCapacity; ++Index)
    {
        if (Index < static_cast<size_t>(Arguments.m_Count))
        {
            ReadValue(pLua, static_cast<int32_t>(Index) + 1, Arguments[Index]);
        }
        else
        {
            Arguments[Index].m_Kind = ScriptValue::Kind::None; // ours, for a call with too few
        }
    }
}

/** @brief 0x1403EFD80 for a command that is done at once, 0x1403EFD00 for one that waits (read). */
int ScriptManager::CallCommand(lua_State* pLua)
{
    auto& Manager = *static_cast<ScriptManager*>(lua_touserdata(pLua, lua_upvalueindex(1)));
    const auto& Command = *static_cast<const ScriptCommand*>(lua_touserdata(pLua, lua_upvalueindex(2)));

    Manager.PrepareCall(pLua, Command.m_pName, true);

    if (Command.m_pWait != nullptr)
    {
        Manager.m_pWait = Command.m_pWait;
        return lua_yield(pLua, 0);
    }

    // Retail leaves the last command's answers there; one that has none answers with those, which no script looks at.
    Manager.m_Call.m_Answers.m_Count = 0;
    Command.m_pFunction(Manager.m_Call);

    const int32_t AnswerCount = Manager.m_Call.m_Answers.m_Count;

    for (int32_t Index = 0; Index < AnswerCount; ++Index)
    {
        PushValue(pLua, Manager.m_Call.m_Answers[Index]);
    }

    return AnswerCount;
}

/** @brief Ours: a command that is not built. It answers 0, which is what most of them answer when nothing is going on (inferred). */
int ScriptManager::CallMissing(lua_State* pLua)
{
    auto& Manager = *static_cast<ScriptManager*>(lua_touserdata(pLua, lua_upvalueindex(1)));
    const char* const pName = lua_tostring(pLua, lua_upvalueindex(2));

    if (Manager.PrepareCall(pLua, pName, false) == 1)
    {
        capgras::Log("not built yet: the script command %s", pName);
    }

    lua_pushnumber(pLua, 0);

    return 1;
}

/** @brief Ours: for a name that is no command, the nil that Lua gives by itself. */
int ScriptManager::FindMissing(lua_State* pLua)
{
    static constexpr int kNameIndex = 2;

    if (lua_type(pLua, kNameIndex) != LUA_TSTRING || *lua_tostring(pLua, kNameIndex) != kCommandMark)
    {
        return 0;
    }

    lua_pushvalue(pLua, lua_upvalueindex(1));
    lua_pushvalue(pLua, kNameIndex);
    lua_pushcclosure(pLua, &ScriptManager::CallMissing, 2);

    // Kept under its name, so the next call goes straight to it.
    lua_pushvalue(pLua, kNameIndex);
    lua_pushvalue(pLua, -2);
    lua_rawset(pLua, LUA_GLOBALSINDEX);

    return 1;
}
