#include "tagscript/TagScriptMachine.h"

#include <algorithm>

using tagscript::Program;
using tagscript::Value;

void TagScriptMachine::Open(const Program& New)
{
    SetProgram(New);
    m_Next = Program::kNotFound;
    m_End = Program::kNotFound;
    m_EachStep = GetProgram().FindFunction("Sync");
    m_ParameterCount = 0;

    Call("Initialize");

    ResetStack(m_StackStart);
    Begin(GetProgram().FindFunction("Execute"), {});
    m_WaitSeconds = 0.0f;
    m_LifeSeconds = 0.0f;
    m_Seconds = 0.0f;
}

void TagScriptMachine::Step(float Seconds)
{
    static constexpr float kEnded = -1.0f;

    m_LifeSeconds += Seconds;
    m_WaitSeconds -= Seconds;
    m_Seconds += Seconds;

    if (m_Next != Program::kNotFound)
    {
        Call(m_End);
        m_End = Program::kNotFound;
        m_Seconds = 0.0f;
        m_WaitSeconds = 0.0f;

        ResetStack(m_StackStart);
        Begin(m_Next, std::span<const Value>(m_Parameters).first(m_ParameterCount));
        m_Next = Program::kNotFound;
    }

    Call(m_EachStep);

    if (m_WaitSeconds > 0.0f || m_LifeSeconds < 0.0f)
    {
        return;
    }

    if (!Resume())
    {
        Call(m_End);
        m_End = Program::kNotFound;
        m_LifeSeconds = kEnded;
    }
}

void TagScriptMachine::Change(int32_t EachStep, int32_t Next, std::span<const Value> Parameters)
{
    m_EachStep = EachStep;
    m_Next = Next;
    m_ParameterCount = std::min(Parameters.size(), kMostParameters);
    std::copy_n(Parameters.begin(), m_ParameterCount, m_Parameters.begin());

    Call(m_End);
    m_End = Program::kNotFound;
}
