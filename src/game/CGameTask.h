#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "game/CTask.h"
#include "capgras/Stopwatch.h"
#include "game/PlayerInput.h"
#include "libtp/res/ResourceLoader.h"

/**
 * @brief The Cavia game itself: brings a map, lets it run and lets go of it when a script asks for another. One map at a time; what lies
 * behind a map's edge comes with the next one, after a loading screen. Class name from RTTI (vtable 0x140CC1698). Built so far: the way of
 * the level through it, and the player's to its entrance. The scripts and the characters say so in the log when it is their turn.
 */
class CGameTask final : public CTask
{
public:
    /**
     * @brief What it waits for. Retail keeps the number of the line in its source at which it goes on (0x140710980, read), and these are
     * those numbers; the names are ours.
     */
    enum class Step : int32_t
    {
        Start = 0,
        MapNamed = 1282,     // the scripts to have named the map and all it needs
        LevelLoaded = 1299,  // the level's PACK
        MeshesLoaded = 1336, // everything else
        MapLeft = 1420,      // the map runs until a script asks for the next one
        MapReleased = 1444,  // the PACKs that belong to it
    };

    /** @brief Why a map ends, for the script of the game. 0x140710940, 0x140710950 and 0x140710960 (read). */
    enum class MapEnd : int32_t
    {
        None = 0,
        NextMap = 2,
        Restart = 3,
        QuickRestart = 4,
    };

    static constexpr size_t kMaxNameLength = 35; // 0x1406EDF30

    /** @brief 0x14130B720. */
    static CGameTask& GetInstance(void);

    /**
     * @brief The map to bring next: the scripts' _LoadMap. 0x1406EDF30 (read). The scripts write it in capitals.
     * @param Entrance where the player comes in: the number of a point in the script's table (0x140414AE0, read). None: without the player,
     * which is ours, to look at a level alone.
     */
    void LoadMap(const char* Name, std::optional<int32_t> Entrance = {});

    /** @brief The end of the map that is there, or on its way. */
    void RequestMapEnd(MapEnd Why = MapEnd::NextMap) noexcept
    {
        m_MapEnd = Why;
        m_bIsEndRequested = true;
    }

    /** @brief Why the last map has ended; stays until the next one is asked for. 0x1407118F0 and 0x140710970 (read). */
    MapEnd GetMapEnd(void) const noexcept { return m_MapEnd; }
    void ForgetMapEnd(void) noexcept { m_MapEnd = MapEnd::None; }

    /** @brief Whoever was chosen is played, and not whom the save names. Ours, for tests. */
    void KeepPlayer(void) noexcept { m_bKeepsPlayer = true; }

    /** @brief 0x140710980 (read). Retail does each step on a thread of its own (0x1403F2CD0) and looks here whether it is done. */
    void Update(float DeltaSeconds) override;

    /** @brief 0x14070CBD0 (read): the actors hand over what is to be drawn. */
    void Draw(void) override;

    /** @brief The part of 0x14070D9B0 (read) that has to do with actors, in its order. */
    void UpdateFight(float DeltaSeconds);
    static void UpdateActors(float DeltaSeconds);

    /** @brief The map that is there or on its way; empty for none. 0x14435AE60. */
    const char* GetMapName(void) const noexcept { return m_MapName.c_str(); }

    /** @brief The map that a script has just named, before the next frame takes it, or else the one that is there. Retail has one name. */
    const char* GetNamedMap(void) const noexcept { return m_NextMapName ? m_NextMapName->c_str() : m_MapName.c_str(); }

    /** @brief What the player's hands ask for in the next frame. Retail asks the devices itself (0x14443E400). */
    void SetPlayerInput(const PlayerInput& Input) noexcept { m_PlayerInput = Input; }

    /**
     * @brief The map is seen from the side, and whoever is played walks along the picture. For its script: _SideViewModeOn and
     * _SideViewModeOff, 0x140706EE0 and 0x140706ED0 (read); the byte is at 0x14435AECF.
     */
    void SetSideView(bool Value) noexcept { m_bIsSideView = Value; }
    bool IsSideView(void) const noexcept { return m_bIsSideView; }

    Step GetStep(void) const noexcept { return m_Step; }
    bool IsMapRunning(void) const noexcept { return m_Step == Step::MapLeft; }

    /** @brief No map is there, on its way or being let go. What retail's flags at +0x68 and +0x6B say. */
    bool IsWithoutMap(void) const noexcept
    {
        return (m_Step == Step::Start || m_Step == Step::MapNamed) && !m_NextMapName;
    }

    /** @brief Whether the level could not be loaded. Ours: retail would wait for ever. */
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

private:
    static bool UseMailBox(void);
    void ChoosePlayer(void) const;
    void BeginMap(void);
    void PlacePlayer(void);
    void UpdateCamera(float DeltaSeconds);
    void ReleaseMap(void);

    /** @brief Says how long the map took, and what the time went into. Ours. */
    void ReportTimes(void) const;

    Step m_Step = Step::Start;      // +0x58
    std::string m_MapName;
    std::optional<std::string> m_NextMapName; // an empty one stands for a script that shows no level
    std::optional<int32_t> m_Entrance; // 0x144374A44
    PlayerInput m_PlayerInput;
    PlayerInput m_LeverInput; // the same, also while something is paused: CameraLever

    capgras::Stopwatch m_MapWatch;         // since the map was named
    tp::res::LoadTimes m_LoadedBefore;     // by then
    double m_LevelSeconds = 0.0;           // until its level was there
    double m_FilesSeconds = 0.0;           // until all files were
    bool m_bKeepsPlayer = false;
    MapEnd m_MapEnd = MapEnd::None; // +0x6C
    bool m_bIsEndRequested = false; // as long as it is not done
    bool m_bHasFailed = false;
    bool m_bIsSideView = false;
};
