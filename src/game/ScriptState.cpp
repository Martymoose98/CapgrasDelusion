#include "game/ScriptState.h"

#include <cstdio>
#include <cstring>

int32_t ScriptValue::GetInt(void) const noexcept
{
    switch (m_Kind)
    {
    case Kind::Int:
        return m_Int;

    case Kind::Number:
        return static_cast<int32_t>(m_Number);

    default:
        return 0;
    }
}

float ScriptValue::GetFloat(void) const noexcept
{
    switch (m_Kind)
    {
    case Kind::Int:
        return static_cast<float>(m_Int);

    case Kind::Number:
        return static_cast<float>(m_Number);

    default:
        return 0.0f;
    }
}

const char* ScriptValue::GetText(void) noexcept
{
    switch (m_Kind)
    {
    case Kind::Text:
        return m_Text;

    case Kind::Int:
        snprintf(m_Text, sizeof(m_Text), "%d", m_Int);
        return m_Text;

    case Kind::Number:
        snprintf(m_Text, sizeof(m_Text), "%f", m_Number);
        return m_Text;

    default:
        return "";
    }
}

void ScriptValue::Set(int32_t Value) noexcept
{
    m_Kind = Kind::Int;
    m_Int = Value;
}

void ScriptValue::Set(float Value) noexcept
{
    SetNumber(Value);
}

void ScriptValue::Set(const char* pValue) noexcept
{
    m_Kind = Kind::Text;
    strncpy_s(m_Text, pValue != nullptr ? pValue : "", kLongestText);
}

void ScriptValue::SetNumber(double Value) noexcept
{
    m_Kind = Kind::Number;
    m_Number = Value;
}

void ScriptValue::SetPointer(void* pValue) noexcept
{
    m_Kind = Kind::Pointer;
    m_pPointer = pValue;
}
