#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "game/ScriptManager.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief What the two scripts above a map have in common: each is one function that runs as long as its part of the game does. In retail
 * ScriptBase<0x20000> (RTTI, vtable 0x140BA67F0), where the number is the memory for Lua; this name is ours.
 */
class UpperScript
{
public:
    /** @brief Asks for a function of a script. Whoever stands above loads it, opens it and lets it go. Slot 4, 0x140413DD0 (read). */
    void SetCall(const char* pScript, const char* pFunction);

    /** @brief It was asked for and is not there yet. */
    bool IsWanted(void) const noexcept { return m_bIsWanted; }
    bool IsRunning(void) const noexcept { return m_bIsRunning; }

    /** @brief Asks for its files. */
    void Load(void);
    bool IsLoading(void) const noexcept { return m_Pack && m_Pack->IsLoading(); }

    /**
     * @brief Starts the machine, runs the script's body and gets its function ready. In retail the machines of these two know 25 and 40
     * commands; ours know those of the maps too, among which these are.
     * @return false if there is no such script.
     */
    bool Open(void);

    /** @brief Lets it go. Slot 3, 0x140414240 (read). */
    void Start(void) noexcept;

    /** @brief Slot 0, 0x140413D40 (read). */
    void Close(void) noexcept;

    const ScriptManager& GetMachine(void) const noexcept { return m_Machine; }

protected:
    UpperScript(void) = default;
    ~UpperScript(void) = default;

    /** @brief At the end of its function: nothing runs any more. */
    void End(void) noexcept;

    ScriptManager m_Machine;                             // +0x0008

private:
    std::string m_Name;                                  // +0x172C
    std::string m_Function;                              // +0x176C
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x217B0
    bool m_bIsWanted = false;                            // +0x1720
    bool m_bIsRunning = false;                           // +0x1721
};

/**
 * @brief The script above all: the way between the title, the options and the game. Class name from RTTI (vtable 0x140BA6828). Its function
 * `root` is one loop over CScriptMan::NextPart.
 */
class RootScriptManager final : public UpperScript
{
public:
    static constexpr const char* kScript = "__root__"; // 0x140415E10
    static constexpr const char* kFunction = "root";

    /** @brief One frame. 0x140414250 (read). */
    void Update(void);

private:
    /** @brief Where Update goes on; the numbers are the lines of retail's source, the names ours. */
    enum class Step : int32_t
    {
        Runs = 766,
        GameAwaited = 743, // the files of the script below; retail opens it on a thread too, line 751
        Ended = 775,
    };

    Step m_Step = Step::Runs; // +0x1718
};

/**
 * @brief The script of the game: the way from map to map. Class name from RTTI (vtable 0x140BA6860). Its function `gameMain` asks for the
 * script of a map, waits until that has ended, looks why and asks for the next one.
 */
class GameScriptManager final : public UpperScript
{
public:
    static constexpr const char* kScript = "__game__"; // in __root__'s call of _StartGame
    static constexpr const char* kFunction = "gameMain";

    /** @brief One frame. 0x140414AE0 (read). */
    void Update(void);

    void Reset(void) noexcept;

private:
    enum class Step : int32_t
    {
        Runs = 1108,
        RadioAwaited = 983,  // the sentence that is being said
        PhaseAwaited = 1021, // the files of the map's script
        Ended = 1115,
    };

    /** @brief The map's script is not there. */
    void GiveUp(void);

    Step m_Step = Step::Runs; // +0x1718
};
