#pragma once

#include <cstdint>
#include <string>

#include "game/CEventMan.h"

/**
 * @brief A scene that a script has started: waits for its end, then has the script's function called. Class name from RTTI (vtable
 * 0x140BA96D8). Retail has room for one; so has this.
 */
class ScriptEventItem
{
public:
    static ScriptEventItem& GetInstance(void);

    /**
     * @brief _StartEventScene and the two like it. 0x140428470 (read). False while there is another one.
     * @param FirstCut where it begins, 0 for its beginning
     * @param pFunction the script's, which learns whether the scene was skipped
     */
    bool Begin(int32_t FirstCut, const char* pFunction, const CEventMan::StartValues& Values);

    /** @brief One frame. 0x140429440 (read). */
    void Update(void);

    /** @brief At the end of a map. */
    void Clear(void) noexcept { *this = {}; }
    bool IsWaiting(void) const noexcept { return m_Step != Step::Nothing; }

private:
    /** @brief The numbers are retail's: the lines in its source where it goes on. */
    enum class Step : int32_t
    {
        Nothing = -1,
        Start = 0,
        SceneRuns = 124,
        FirstFrameAfter = 134,
        SecondFrameAfter = 135,
        CallsFunction = 136,
    };

    void CallFunction(bool IsSkipped);

    Step m_Step = Step::Nothing;     // +0x18
    std::string m_Function;          // +0x20
    CEventMan::StartValues m_Values; // +0x62, +0x68, +0x6C
    int32_t m_FirstCut = 0;          // +0x64
    bool m_bIsSkipped = false;       // +0x70
};
