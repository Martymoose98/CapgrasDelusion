#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "tagscript/Program.h"

namespace tagscript
{

/** @brief What the stack holds: 4 bytes, a number or a whole number. The code knows which; nothing else tells. */
class Value
{
public:
    constexpr Value(void) = default;
    constexpr explicit Value(uint32_t Bits) noexcept : m_Bits(Bits) {}
    constexpr explicit Value(int32_t Number) noexcept : m_Bits(static_cast<uint32_t>(Number)) {}
    constexpr explicit Value(float Number) noexcept : m_Bits(std::bit_cast<uint32_t>(Number)) {}

    constexpr uint32_t GetBits(void) const noexcept { return m_Bits; }
    constexpr int32_t GetInt(void) const noexcept { return static_cast<int32_t>(m_Bits); }
    constexpr float GetFloat(void) const noexcept { return std::bit_cast<float>(m_Bits); }

private:
    uint32_t m_Bits = 0;
};

static_assert(sizeof(Value) == 4);

/**
 * @brief Runs the programs of animals, bosses and bullets: a stack of values, and 56 instructions, of which the game's programs use 28.
 * Class name from RTTI (its functions at 0x140AE1C18); what retail has in RefMachine, the program, is in here as well. Who derives from
 * it brings the functions of the game that a program calls.
 */
class Machine
{
public:
    static constexpr size_t kStackSize = 4096; // ours; in retail who owns the machine brings the stack

    explicit Machine(size_t StackSize = kStackSize) : m_Stack(StackSize) {}
    virtual ~Machine(void) = default;

    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    /** @brief Takes a program and runs its first function, which sets the values that last. 0x140116C80 (read). */
    void SetProgram(const Program& New);
    const Program& GetProgram(void) const noexcept { return m_Program; }

    /**
     * @brief Runs a function of the program to its end; nothing for kNotFound. 0x140115150 with 0x140115200 (read).
     * @return what the function answers: every one leaves a value, most of them 0
     */
    Value Call(int32_t Function, std::span<const Value> Arguments = {});
    Value Call(std::string_view Function) { return Call(m_Program.FindFunction(Function)); }

    /** @brief One of the values that last from one call to the next. */
    Value GetGlobal(uint32_t Number) const noexcept;

    /** @brief Whether the program did what none of the game's does, such as to leave its stack or its code. Then it runs no more. */
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

protected:
    /**
     * @brief A function of the game, slot 2 in retail. What it answers it pushes; the arguments are gone after it.
     * @return whether the machine is to let go; who runs it goes on at once, in all that is read so far
     */
    virtual bool CallNative(uint32_t Number, std::span<const Value> Arguments) = 0;

    void Push(Value New) { At(m_Top++) = New; }

    // For a function that runs over many frames: it goes on whenever the game has let go of it.

    /** @brief Forgets all functions that run, and what lies above a place in the stack. Slot 1, 0x14010AF00 (read). */
    void ResetStack(int32_t Top) noexcept;

    /** @brief Gets a function ready, which runs with Resume(). 0x140116FF0 with 0x140115200 (read). @return false for one there is not */
    bool Begin(int32_t Function, std::span<const Value> Arguments);

    /** @brief Until the game lets go of it. Slot 4, 0x140108C00 (read). @return whether there is more of it */
    bool Resume(void);

private:
    /** @brief One instruction after the other until a function returns to the end of the code, or the game lets go. 0x1400FD210 (read). */
    void Run(void);

    /** @brief Those that only take values and leave one, for Run. */
    void Compute(uint32_t Number);

    /** @brief Those that hold a value of the function against one in the code. */
    void CompareLocal(uint32_t Number, Value Local, Value Constant);

    /** @return whether the machine is to let go */
    bool CallGameFromStack(uint32_t Number, uint32_t Count);
    bool CallGameFromCode(uint32_t Number, uint32_t Position, uint32_t Count);

    void Fail(void) noexcept { m_bHasFailed = true; }
    Value& At(int64_t Index) noexcept;
    Value& Top(void) noexcept { return At(int64_t{ m_Top } - 1); }
    Value Pop(void) noexcept { return At(--m_Top); }
    Value& GlobalAt(uint32_t Number) noexcept { return At(static_cast<int64_t>(m_Stack.size()) - 1 - Number); }
    uint32_t ReadCode(size_t Position) noexcept;
    uint32_t GetCodeSize(void) const noexcept { return static_cast<uint32_t>(m_Program.GetCode().size()); }

    Program m_Program;
    std::vector<Value> m_Stack; // +0x10; the values that last lie at its end, the first one last
    Value m_Nothing;            // stands for a place that there is not
    int32_t m_Top = 0;          // +0x08, how many there are
    int32_t m_Frame = 0;        // +0x0C, where the function that runs has its own
    uint32_t m_Position = 0;    // +0x18, in the code
    bool m_bHasFailed = false;
};

} // namespace tagscript
