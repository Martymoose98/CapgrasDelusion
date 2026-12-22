#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * @brief One value on its way between a script and a command of the game: 144 bytes, as in retail. It has no type information, so the names
 * are ours.
 */
struct ScriptValue
{
    enum class Kind : int32_t
    {
        None = 0,
        Number = 1,
        Text = 2,
        Pointer = 3,
        Int = 4, // commands answer with these; a script's own numbers are Number
    };

    static constexpr size_t kTextSize = 128;
    static constexpr size_t kLongestText = 126; // longer ones are cut there (0x1403EF8F0 and 0x1403F01A0, read)

    Kind m_Kind = Kind::None;

    union
    {
        double m_Number = 0.0;
        void* m_pPointer;
        int32_t m_Int;
    };

    char m_Text[kTextSize] = {};

    /** @brief A number without its fraction; 0 for anything else. 0x1403EFA60 (read). */
    int32_t GetInt(void) const noexcept;

    /** @brief 0 for anything that is no number. 0x1403EFA80 (read). */
    float GetFloat(void) const noexcept;

    /**
     * @brief The text; a number is written out first. 0x1403EFAB0 (read).
     * @return empty for anything else. Retail answers a null there, which its callers do not expect.
     */
    const char* GetText(void) noexcept;

    /** @brief 0x1403EF8C0, 0x1403EF8D0 and 0x1403EF8F0 (read). */
    void Set(int32_t Value) noexcept;
    void Set(float Value) noexcept;
    void Set(const char* pValue) noexcept;

    /** @brief The parts of 0x1403F01A0 (read) for a number and for something of the game's own. */
    void SetNumber(double Value) noexcept;
    void SetPointer(void* pValue) noexcept;
};

static_assert(sizeof(ScriptValue) == 144);

/** @brief The values of one call. Retail has the same 13 places and does not look whether they are enough; ours lets go of the rest. */
struct ScriptValues
{
    static constexpr size_t kCapacity = 13;

    int32_t m_Count = 0;
    std::array<ScriptValue, kCapacity> m_Values;

    /** @brief The value at a place, whether the caller gave one or not. 0x1403EFA40 (read). */
    ScriptValue& operator[](size_t Index) noexcept { return m_Values[Index]; }
    const ScriptValue& operator[](size_t Index) const noexcept { return m_Values[Index]; }

    void Clear(void) noexcept { *this = {}; }

    template <typename Value>
    void Add(Value New) noexcept
    {
        if (static_cast<size_t>(m_Count) < kCapacity)
        {
            m_Values[m_Count++].Set(New);
        }
    }
};

/** @brief Where something that takes more than a frame goes on. Class name from RTTI (vtable 0x140BA0370). */
class ScriptState
{
public:
    static constexpr int32_t kStart = 0;

    virtual ~ScriptState(void) = default;

    int32_t m_Step = kStart; // +0x08: retail keeps the number of the line in its source, 0 for the first time
};

/**
 * @brief What a command gets: its arguments, what it keeps while it waits, and its answers. Retail's object starts with a ScriptState and
 * is 0x1618 bytes long; its own name is not in the type information, so this one is ours.
 */
struct ScriptCall
{
    ScriptState m_State;
    ScriptValues m_Arguments; // +0x010
    ScriptValues m_Kept;      // +0x768
    ScriptValues m_Answers;   // +0xEC0

    int32_t GetInt(size_t Index) const noexcept { return m_Arguments[Index].GetInt(); }
    float GetFloat(size_t Index) const noexcept { return m_Arguments[Index].GetFloat(); }
    const char* GetText(size_t Index) noexcept { return m_Arguments[Index].GetText(); }

    /** @brief The one answer that nearly every command with an answer has. */
    template <typename Value>
    void Answer(Value New) noexcept
    {
        m_Answers.m_Count = 0;
        m_Answers.Add(New);
    }
};
