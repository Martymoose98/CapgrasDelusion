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

    /** @brief Calls it now, and it is not called again. */
    void RunEnd(void);

    float GetSeconds(void) const noexcept { return m_Seconds; } // since the function that runs began, +0x9C

    /** @brief Since something ran at all, but below 0 for a second after it has ended by itself. +0x98. */
    float GetLifeSeconds(void) const noexcept { return m_LifeSeconds; }

    /** @brief How long this step is. +0x90. */
    float GetStepSeconds(void) const noexcept { return m_StepSeconds; }

    /**
     * @brief Whether a function is the one that runs over the frames: native function 14, 0x140129129 (read). Once it has ended by itself
     * it is the one that was asked for last, which may have yet to begin.
     */
    bool IsRunning(int32_t Function) const noexcept { return IsIt(Function, m_Phase == Phase::Ended ? m_Asked : m_Running); }

    /** @brief The name of the function that runs over the frames, for the log. */
    std::string_view GetRunningName(void) const noexcept { return GetProgram().GetFunctionName(m_Running); }

    /** @brief Whether it is the one that was asked for before that. Native function 15, 0x140129182 (read). */
    bool HasRunBefore(int32_t Function) const noexcept { return IsIt(Function, m_AskedBefore); }

private:
    /** @brief +0x78, as far as somebody asks. */
    enum class Phase : int32_t
    {
        Runs = 1, // in retail 0 as long as the function for each step does
        Ended = 2,
    };

    /** @brief A function that the program does not have is none of them. */
    static bool IsIt(int32_t Function, int32_t Other) noexcept
    {
        return Function != tagscript::Program::kNotFound && Function == Other;
    }

    Phase m_Phase = Phase::Runs;
    int32_t m_Running = tagscript::Program::kNotFound;     // +0x80 of the machine, there its name
    int32_t m_Asked = tagscript::Program::kNotFound;       // +0x16750 of the actor
    int32_t m_AskedBefore = tagscript::Program::kNotFound; // +0x16758 of it
    float m_StepSeconds = 0.0f;                            // +0x90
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
