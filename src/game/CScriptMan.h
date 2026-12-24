#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "game/CGameTask.h"
#include "game/RootScriptManager.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptManager.h"
#include "game/ScriptTable.h"
#include "game/TitleMenu.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The script of a map ("phase" in the scripts' own words). Class name from RTTI (vtable 0x140BA68D0); it is a ScriptBase<0x190000>,
 * where the number is the memory for Lua. Two more of the kind stand above it: RootScriptManager and GameScriptManager.
 *
 * Only one function of the script runs at a time. The first is `load`, which names the level; when the map is there comes `start`; from
 * then on those that the script itself has asked for (ScriptCallbacks), one after the other.
 */
class PhaseScriptManager
{
public:
    /** @brief Where Update goes on. Retail keeps the number of the line in its source (0x140415710, read); the names are ours. */
    enum class Step : int32_t
    {
        Start = 0,
        MapAwaited = 1603,
        StartHeld = 1646,
        StartRuns = 1652,
        CallHeld = 1709,
        CallRuns = 1731,
        CallEnded = 1736,
        Idle = 1741,
        Ended = 1745,
    };

    /** @brief The map's own table, and the one with its cameras; without sheets if there is none. */
    enum Table : int32_t
    {
        Table_Map,
        Table_Camera,
        Table_Count,
    };

    /** @brief 0x1404150E0 and 0x140415050 (read). */
    void Close(void) noexcept;

    /** @brief The tables of a script's package. A part of 0x140415150 (read). The package has to stay. */
    void OpenTables(const char* pName, std::span<const uint8_t> Package);

    /**
     * @brief Starts the machine, runs the map's script and the one that all maps share, and in them `load` to its end. 0x140415150 (read).
     * @param pName in capitals
     * @param Package the script's .pak
     * @param Library the .pak of __lib__
     * @return false if there is no script or it cannot be loaded.
     */
    bool Open(const char* pName, std::span<const uint8_t> Package, std::span<const uint8_t> Library);

    /** @brief Lets it go. 0x140414240 (read). */
    void Start(void) noexcept { m_bIsRunning = true; }

    /** @brief The script asked for another map: nothing more of it runs. A part of 0x14041EA70 (read). */
    void RequestEnd(void) noexcept { m_bIsRunning = false; }

    /**
     * @brief One frame. 0x140415710 (read).
     * @param HasMapBegun the level is there, and whoever is in it
     * @param IsHeld a pause that stops the scripts too
     */
    void Update(const ScriptCallbacks::Frame& Now, bool HasMapBegun, bool IsHeld);

    bool IsOpen(void) const noexcept { return m_Machine.IsOpen(); }
    bool HasEnded(void) const noexcept { return m_Step == Step::Ended; }
    Step GetStep(void) const noexcept { return m_Step; }
    const ScriptTable& GetTable(Table Which) const noexcept { return m_Tables[Which]; }
    const ScriptManager& GetMachine(void) const noexcept { return m_Machine; }

    /** @brief Whether the callbacks are looked at while a function of the script runs. Off unless a script asks for it. */
    void SetCallbacksDuringCalls(bool AreOn) noexcept { m_bCallbacksDuringCalls = AreOn; }

private:
    bool ResumeStart(bool IsHeld);
    void ResumeCall(bool IsHeld);
    void BeginNext(const ScriptCallbacks::Frame& Now, bool IsHeld);

    ScriptManager m_Machine;                       // +0x0008
    Step m_Step = Step::Start;                     // +0x1718
    bool m_bIsRunning = false;                     // +0x1721
    std::array<ScriptTable, Table_Count> m_Tables; // +0x1917C0
    bool m_bCallbacksDuringCalls = false;          // +0x191850
};

/**
 * @brief The scripts of the game. Class name from RTTI (vtable 0x140BA6988, a CTask); the object is at 0x14484CF20. It has the script of
 * the map that is there, brings the next one when a script asks for it, and knows what the commands ask about.
 */
class CScriptMan
{
public:
    using Table = PhaseScriptManager::Table;
    static constexpr Table Table_Map = Table::Table_Map;
    static constexpr Table Table_Camera = Table::Table_Camera;

    /** @brief What a pause stops, as far as it is known; the whole number is at 0x14435AF84. */
    enum Pause : uint32_t
    {
        Pause_Actors = 0x1, // all of them but the player: 0x14014B490. Then nobody moves either, the player included: 0x14014D890
        Pause_Fight = 0x2,  // the player, the actors, their hits and how they move: 0x14070DCB6 in CGameTask::Update
        Pause_World = 0x4,  // wind and light of the map, and who goes a way: 0x14070DC2F and 0x14070DDD8 (read)
        Pause_Scripts = 0x10,
        Pause_Timers = 0x20, // of the scripts, _Wait among them
        Pause_Marks = 0xC0,  // with one of these two the marks of ActionMarkers cannot be hit: 0x14036EA80 (read)
    };

    /** @brief What the commands ask of the player's settings, which stand in front of all save files (SystemSaveData). */
    struct Settings
    {
        uint32_t m_Endings = 0; // EndingFlag
        std::array<uint32_t, 3> m_Clothes = {}; // SystemSaveData::m_Clothes
        TextLanguage m_Language = TextLanguage::English;
    };

    /** @brief The part of the game that comes next. The numbers are those of the script `__root__`; the names are ours. */
    enum class NextPart : int32_t
    {
        None = 0,
        TitleWithLogos = 1,
        Title = 2, // from "press any button" on
        Options = 3,
        NewGame = 4,
        LoadGame = 5,
        Game = 6,
        TitleMenu = 8,
        End = 9,
    };

    static CScriptMan& GetInstance(void);

    void SetSettings(const Settings& New) noexcept { m_Settings = New; }
    const Settings& GetSettings(void) const noexcept { return m_Settings; }

    /**
     * @brief Ours, for what does not come from a script: a name from the command line, or that of a level that is looked at alone. The
     * archives tell small letters from capitals, and nearly all scripts have capitals only: what is not there as it is typed is asked for
     * in capitals.
     */
    static std::string FindName(const std::string& Typed);

    /** @brief Asks for a script with its tables. Most levels have one of their own name. 0x140415610 (read). */
    void Load(const char* pName);
    bool IsLoading(void) const noexcept;

    /** @brief The tables alone, for a map without its script. */
    void OpenTables(void);

    /** @brief Begins with the script above all others, and so with the title. In 0x140415CC0 and 0x140415E10 (read). */
    void StartGame(NextPart First = NextPart::TitleWithLogos);

    /** @brief What the script above all others is to do next. 0x14484CF80. */
    NextPart GetNextPart(void) const noexcept { return m_NextPart; }
    void SetNextPart(NextPart Part) noexcept
    {
        m_NextPart = Part;
        m_bIsQuitWanted = m_bIsQuitWanted || Part == NextPart::End;
    }

    /**
     * @brief Whether the player leaves the program. In retail no script is asked: "yes" closes the program at once (0x140499560 and
     * 0x1404EF770, by 0x140052170, read). Kept here, because the script above all others ends as well, and shows nothing from then on.
     */
    bool IsQuitWanted(void) const noexcept { return m_bIsQuitWanted; }

    /**
     * @brief Begins with a map: the script of the game runs without the one above it. Ours, for tests.
     * @param Entrance the number of the point where the player comes in; 0 counts as 1
     */
    void StartPhase(const char* pName, int32_t Entrance);

    /** @brief Asks for the script of a map, which then says what level it wants. 0x14041EB10 (read). */
    void SetPhase(const char* pName);

    /** @brief What GameScriptManager needs for that: whether there is one to bring, its files, its start, and its part of a frame. */
    bool IsPhaseWanted(void) const noexcept { return !m_WantedName.empty(); }
    void LoadPhase(void);
    bool OpenPhase(void);
    void UpdatePhase(void);

    /** @brief Nothing more of the map's script runs, and the map goes. */
    void EndPhase(CGameTask::MapEnd Why) noexcept;

    GameScriptManager& GetGame(void) noexcept { return m_Game; }

    /** @brief 0x14435AEA8. */
    const char* GetRealNextPhase(void) const noexcept { return m_RealNextPhase.c_str(); }
    void SetRealNextPhase(const char* pName) { m_RealNextPhase = pName; }

    /** @brief The next map, for the script of this one. 0x14041EA70 (read). */
    void ChangeMap(const char* pName, int32_t Entrance);

    /** @brief The same map from its beginning. 0x14041EAE0 (read). */
    void RestartPhase(bool IsQuick);

    /** @brief The script that a save goes on with; the map that is there stays. 0x1406FE790 (read). */
    void SetNextPhase(const char* pName, int32_t Entrance) noexcept;

    /** @brief One frame of the scripts; CGameTask's comes behind it. */
    void Update(float DeltaSeconds);

    /** @brief At the end of the map. */
    void Unload(void) noexcept;

    /** @brief Lets go of what all maps share, before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept;

    /** @brief A point of either table by its number. 0x14041E0F0 (read). */
    bool FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept;

    const ScriptTable& GetTable(Table Which) const noexcept { return m_Phase.GetTable(Which); }

    /** @brief The table that all maps share: who the people and the enemies are. 0x1448921F0. */
    const ScriptTable& GetGameTable(void) const noexcept { return m_GameTable; }
    PhaseScriptManager& GetPhase(void) noexcept { return m_Phase; }
    const char* GetPhaseName(void) const noexcept { return m_Name.c_str(); }

    int32_t GetEntrance(void) const noexcept;
    float GetDeltaSeconds(void) const noexcept { return m_Frame.m_DeltaSeconds; }
    const ScriptCallbacks::Frame& GetFrame(void) const noexcept { return m_Frame; }

    /** @brief 0x1403B1370 and 0x1403B05A0 (read), which belong to an object that also has much else in it. */
    void SetPause(uint32_t Bits) noexcept { m_Pause = Bits; }
    uint32_t GetPause(void) const noexcept { return m_Pause | m_MenuPause; }

    /** @brief What stands still for a menu over the map, whatever the scripts want. 0x1403B1900 (read). */
    void SetMenuPause(uint32_t Bits) noexcept { m_MenuPause = Bits; }

    /** @brief Whether this map is on its way out, because its script has asked for the next one. Ours. */
    bool IsChangingMap(void) const noexcept { return m_bIsMapEnding; }

    /** @brief Ours: whether maps come and go by their scripts. */
    bool IsRunningPhases(void) const noexcept { return m_bRunsPhases; }

    /** @brief Whether the script that was asked for is not there. Ours: retail would wait for ever. */
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

    /** @brief Ours, for a program that runs a script without the rest of the game. */
    void SetFrame(const ScriptCallbacks::Frame& Frame) noexcept { m_Frame = Frame; }

    /** @brief The seconds since a script has started this clock, 0 if none did. 0x144348590 and 0x144348594 (read); it goes on in menus. */
    void StartGlobalTime(void) noexcept { m_GlobalSeconds = 0.0f; }
    float GetGlobalSeconds(void) const noexcept { return m_GlobalSeconds.value_or(0.0f); }

private:
    std::span<const uint8_t> GetPackage(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack, const std::string& Name) const;
    void LookAtPlayer(float DeltaSeconds);
    void Begin(UpperScript& Top, const char* pScript, const char* pFunction);
    bool IsMapShown(void);

    RootScriptManager m_Root;                               // +0x002308
    GameScriptManager m_Game;                               // +0x023B10
    UpperScript* m_pTop = nullptr;                          // the one of them that stands above everything
    PhaseScriptManager m_Phase;                             // +0x0454A0
    std::string m_Name;                                     // the phase's +0x172C, in capitals
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;    // the phase's +0x1917B0
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Library; // +0x1D6CF8
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_GamePack;
    ScriptTable m_GameTable;     // +0x0452D0
    std::string m_WantedName;    // of the script that was asked for and is not there yet; empty for none
    std::string m_RealNextPhase; // 0x14435AEA8
    NextPart m_NextPart = NextPart::None; // +0x60
    Settings m_Settings;
    ScriptCallbacks::Frame m_Frame;
    std::optional<float> m_GlobalSeconds;
    uint32_t m_Pause = 0;     // 0x14435AF84
    uint32_t m_MenuPause = 0; // 0x14435AF8C
    bool m_bRunsPhases = false;
    bool m_bIsQuitWanted = false;
    bool m_bIsMapEnding = false;
    bool m_bHasFailed = false;
};
