#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "tagscript/Machine.h"

/**
 * @brief The machine of an animal or a boss: one function of its program, "Execute" at first, runs over many frames and waits in between.
 * The program goes over to another one whenever it wants to do something else. Class name from RTTI (its functions at 0x140AE1C38).
 */
class TagScriptMachine : public tagscript::Machine
{
public:
    static constexpr size_t kMostParameters = 10;

    /** @param StackStart where the values of Execute begin; those below it are not used here */
    TagScriptMachine(size_t StackSize, int32_t StackStart) : Machine(StackSize), m_StackStart(StackStart) {}

    /** @brief A new program, which begins with its functions Initialize and Execute. 0x140116C80 and 0x140117030 (read). */
    void Open(const tagscript::Program& New);

    /** @brief One frame of it. 0x140116A40 (read). */
    void Step(float Seconds);

    // What a program says of itself while it runs.

    /** @brief The function that runs goes on after so many seconds, or in the next frame. +0x94. */
    void Wait(float Seconds) noexcept { m_WaitSeconds = Seconds; }

    /**
     * @brief From the next step on another function runs instead. The one for the end runs now. Native function -28, 0x1401285A9 (read).
     * @param EachStep the function that is called at the beginning of every step from now on
     */
    void Change(int32_t EachStep, int32_t Next, std::span<const tagscript::Value> Parameters);

    /** @brief A function that is called once, when the one that runs now is over. +0xB0. */
    void SetEnd(int32_t Function) noexcept { m_End = Function; }

    float GetSeconds(void) const noexcept { return m_Seconds; } // since the function that runs began, +0x9C

private:
    int32_t m_StackStart;                                          // +0xB4
    int32_t m_Next = tagscript::Program::kNotFound;                // +0x7C
    int32_t m_EachStep = tagscript::Program::kNotFound;            // +0xAC
    int32_t m_End = tagscript::Program::kNotFound;                 // +0xB0
    float m_WaitSeconds = 0.0f;                                    // +0x94
    float m_LifeSeconds = 0.0f;                                    // +0x98, below 0 for a second after a function has ended by itself
    float m_Seconds = 0.0f;                                        // +0x9C
    std::array<tagscript::Value, kMostParameters> m_Parameters;    // +0x16770 of the actor
    size_t m_ParameterCount = 0;                                   // +0x167A0 of the actor
};
