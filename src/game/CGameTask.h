#pragma once

#include <cstdint>
#include <string>

#include "game/CTask.h"

/**
 * @brief The Cavia game itself: brings a map, lets it run and lets go of it when a script asks for another. One map at a time; what lies
 * behind a map's edge comes with the next one, after a loading screen. Class name from RTTI (vtable 0x140CC1698). Built so far: the way of
 * the level through it. The scripts, the player and the characters say so in the log when it is their turn.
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

    static constexpr size_t kMaxNameLength = 35; // 0x1406EDF30

    /** @brief 0x14130B720. */
    static CGameTask& GetInstance(void);

    /** @brief The map to bring next: the scripts' _LoadMap. 0x1406EDF30 (read). The scripts write it in capitals. */
    void LoadMap(const char* Name);

    /** @brief The end of the map that is there: what is left of the scripts' _ChangeMap here. 0x140710940 (read). */
    void RequestMapEnd(void) noexcept { m_bIsEndRequested = true; }

    /** @brief 0x140710980 (read). Retail does each step on a thread of its own (0x1403F2CD0) and looks here whether it is done. */
    void Update(float DeltaSeconds) override;

    /** @brief The map that is there or on its way; empty for none. 0x14435AE60. */
    const char* GetMapName(void) const noexcept { return m_MapName.c_str(); }

    Step GetStep(void) const noexcept { return m_Step; }
    bool IsMapRunning(void) const noexcept { return m_Step == Step::MapLeft; }

    /** @brief Whether the level could not be loaded. Ours: retail would wait for ever. */
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

private:
    void BeginMap(void);
    void ReleaseMap(void);

    Step m_Step = Step::Start;      // +0x58
    std::string m_MapName;
    std::string m_NextMapName;
    bool m_bIsEndRequested = false; // +0x6C
    bool m_bHasFailed = false;
};
