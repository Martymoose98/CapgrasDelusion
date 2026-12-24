#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "game/ScriptState.h"
#include "libtp/math/KMath.h"

class ScriptTable;
struct ScriptArea;

/** @brief A place out of a level that the scripts watch, a box or a cylinder: LevelEventBox and LevelEventCylinder. */
struct ScriptLevelArea
{
    int32_t m_Number = 0;
    bool m_bIsCylinder = false;
    bool m_bHeightCounts = false;
    tp::K_MATH::CVector m_Center;
    tp::K_MATH::CVector m_Angles;   // radians
    tp::K_MATH::CVector m_HalfSize; // of a cylinder: the radius, half its length and nothing

    /** @brief 0x140410B10 and 0x140411080 (read). */
    bool Contains(const tp::K_MATH::CVector& Point) const noexcept;
};

/**
 * @brief What the scripts wait for: a function of the script is to be called when a time has passed, the player comes to a place, a
 * message arrives. The object is at 0x14122D440; it has no type information, so the names are ours.
 *
 * Nothing calls a script from here. What has happened is kept until the script asks for the next call, one a frame at most.
 */
class ScriptCallbacks
{
public:
    /** @brief The numbers are retail's (the commands give them to 0x1404117D0), the names ours. A higher number is served first. */
    enum class Kind : int32_t
    {
        None = -1,
        Timer = 0,      // stands still while the scripts are paused
        RealTimer = 1,  // does not
        ActorsDead = 2, // no more than so many are left of those with one number of the script's
        GroupsDead = 3, // the same of those with the numbers from one to another
        EnterArea = 4,
        LeaveArea = 5,
        PlayerInBox = 6,
        CameraEntersArea = 7,
        CameraLeavesArea = 8,
        PlayerDead = 9,
        PlayerMoves = 10,
        PadInput = 12,
        ActorLife = 14,
        PlayerLevel = 15,
        Message = 16,
        ActionTarget = 17, // a place where the player can press a button
        UniqueActorLife = 18,
        BoxGameClear = 19,
        ItemCount = 20,
    };

    enum class Mode : int32_t
    {
        Once = 0,
        Always = 1,
    };

    /** @brief How a value is compared with that of a script. The numbers are retail's (0x140412690, read). */
    enum class Comparison : int32_t
    {
        Equal = 0,
        Other = 1,
        AtLeast = 2,
        Above = 3,
        AtMost = 4,
        Below = 5,
    };

    static bool Compare(Comparison How, float Left, float Right) noexcept;

    /** @brief What the player's feet do, while nothing else is done with them. */
    enum class Walk : uint8_t
    {
        Other,
        Stands,
        Walks,
        Runs,
        Dashes,
    };

    /** @brief The buttons that scripts can wait for. The numbers are the scripts' own (0x140412690, read). */
    enum class Button : int32_t
    {
        Any = 0,
        Unknown1 = 1, // the logical button 0x200; no script asks for it
        Decide = 2,
        Cancel = 3,
    };

    /** @brief What happens round the scripts in a frame. */
    struct Frame
    {
        float m_DeltaSeconds = 0.0f;
        bool m_bTimersPaused = false;
        bool m_bHasPlayer = false;
        tp::K_MATH::CVector m_Player;
        tp::K_MATH::CVector m_PlayerBefore; // a frame ago
        Walk m_PlayerWalk = Walk::Other;
        float m_PlayerLifeShare = 0.0f;
        tp::K_MATH::CVector m_Camera;
        tp::K_MATH::CVector m_CameraBefore;
        bool m_bHasAnyButton = false; // something is down
        uint8_t m_Decide = 0;         // ButtonBits
        uint8_t m_Cancel = 0;
    };

    struct Call
    {
        std::string m_Function;
        ScriptValues m_Arguments;
    };

    static constexpr size_t kCapacity = 256;
    static constexpr size_t kRequestCapacity = 64;
    static constexpr int32_t kMessageCount = 1024;
    using Values = std::array<float, 4>;

    static ScriptCallbacks& GetInstance(void);

    /** @brief At the start and the end of a map: everything is forgotten, the places too. 0x140413390 (read). */
    void Clear(void);

    /** @brief Only what the scripts wait for. 0x140413660 (read). */
    void ClearCallbacks(void);

    /** @brief 0x140411EF0 (read): a table with places. It has to stay until Clear. */
    void AddTable(const ScriptTable& Table) { m_Tables.push_back(&Table); }

    /** @brief 0x140411E10 (read). */
    void AddLevelArea(const ScriptLevelArea& Area) { m_LevelAreas.push_back(Area); }

    /** @brief A place that nobody is ever in. 0x14040F410, 0x140411460 and 0x140411410 (read from the commands that call them). */
    void DisableArea(int32_t Number);
    void EnableArea(int32_t Number);
    void EnableAllAreas(void) noexcept { m_DisabledAreas.clear(); }

    /** @brief Whether a place is in an area of the scripts, for those who do not come from somewhere. 0x1404199D0 (read at its callers). */
    bool IsInside(int32_t Area, const tp::K_MATH::CVector& Place) const noexcept { return IsInArea(Area, Place, Place); }

    /** @brief Whether coming into places and leaving them counts at all. +0xA0910, 0x1404117C0 (read). */
    void SetAreasCount(bool Value) noexcept { m_bAreasCount = Value; }

    /**
     * @brief Waits for something. 0x1404117D0 (read). With all places taken it does nothing.
     * @param pFunction the function of the script to call
     * @param Id by which the script can take it back
     * @param Number what it is about: a time in seconds, the number of a place or of a message
     * @param Second what else there is to it
     */
    void Add(const char* pFunction, int32_t Id, Kind What, Mode Repeat, const Values& Details, const Frame& Now);

    /** @brief 0x140413730 and 0x1404137D0 (read). An empty name stands for all of them. */
    void Remove(int32_t Id);
    void Remove(const char* pFunction);

    /** @brief What the function gets when it is called. 0x140413A10 (read). */
    void SetArguments(int32_t Id, const ScriptValues& Arguments);

    /** @brief A message for the scripts. 0x14040F550 (read): it is lost if no function waits for it. */
    void AnnounceMessage(int32_t Number) noexcept;

    /** @brief The player has beaten somebody of a class: every function that waits for that is asked for. 0x1404112E0 (read). */
    void AnnounceKill(int32_t ClassNumber);

    /** @brief Waits for that until the map ends. 0x14040F4B0 (read). */
    void AddKillCallback(int32_t ClassNumber, const char* pFunction);

    /** @brief 0x140411510 (read). */
    void RemoveKillCallback(int32_t ClassNumber);

    /** @brief The player has used the place with this number (ActionTargets). 0x14040F390 (read). */
    void AnnounceUse(int32_t Id) { m_Used.push_back(Id); }

    /** @brief Asks for a function at once, whatever happens: the game's own parts do. 0x140411C20 and 0x140413A70 (read), in one. */
    bool Request(const char* pFunction, const ScriptValues* pArguments = nullptr);

    /** @brief Looks what has happened. 0x140412690 (read). */
    void Update(const Frame& Now);

    /** @brief What calls a function of the script later, by Request; nothing for an empty name. 0x140411C20 (read at its callers). */
    static std::function<void(void)> MakeRequest(std::string Function);

    /** @brief The next function to call, if there is one. 0x140413260 (read). */
    std::optional<Call> TakeNext(bool TimersPaused);

    /** @brief A place of the map's table, or null. */
    const ScriptArea* FindArea(int32_t Number) const noexcept;

    /**
     * @brief Where somebody has to go who shall leave a place in a direction: so far beyond its edge. 0x140418E30 (read in part). Without
     * the place it is where they are.
     *
     * Not read: how far to the side of the middle retail lets them (0x140416380 with the last two numbers). Ours goes straight on.
     */
    tp::K_MATH::CVector FindWayOut(int32_t Number, const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& Direction,
                                   float Distance) const noexcept;

    /** @brief Whether somebody is in a place, or goes through its gate. 0x140412040 (read). */
    bool IsInArea(int32_t Number, const tp::K_MATH::CVector& Now, const tp::K_MATH::CVector& Before) const noexcept;

    size_t GetCount(void) const noexcept;

private:
    /** @brief Retail's is 1992 bytes. */
    struct Callback
    {
        int32_t m_Id = 0;              // +0x00
        Kind m_Kind = Kind::None;      // +0x04
        Mode m_Mode = Mode::Once;      // +0x08
        std::string m_Function;        // +0x0C
        bool m_bHasHappened = false;   // +0x4C
        int32_t m_Number = 0;          // +0x50, of what it is about: an area, a message, a kind of thing
        int32_t m_LastNumber = 0;      // of a row of groups; they keep their numbers at +0x54 to +0x5C
        int32_t m_MostLeft = 0;        // of the groups
        Comparison m_Comparison = Comparison::Equal; // of a life or a count with m_Value
        float m_Value = 0.0f;                        // the same place as m_Seconds
        bool m_bWasInside = false;     // +0x54
        bool m_bIsPress = false;       // of a button: that it goes down, not that it is down
        float m_Seconds = 0.0f;        // +0x60
        float m_SecondsLeft = 0.0f;    // +0x64
        ScriptValues m_Arguments;      // +0x70
    };

    void UpdateOne(Callback& Waiting, const Frame& Now);
    void UpdateArea(Callback& Waiting, const Frame& Now) const noexcept;
    static bool IsButton(const Callback& Waiting, const Frame& Now);
    void Forget(const Callback& Waiting);

    std::vector<Callback> m_Callbacks;         // retail: 256 places, sorted by their kind
    std::vector<Call> m_Requests;              // +0x80BE8, 64 places
    std::array<bool, kMessageCount> m_Messages = {}; // +0x9F5E8
    std::vector<int32_t> m_Used;               // +0x9F668, places by their number
    std::vector<std::pair<int32_t, std::string>> m_KillCallbacks; // +0x9F730
    std::vector<const ScriptTable*> m_Tables;  // +0x7CB08
    std::vector<ScriptLevelArea> m_LevelAreas; // +0x7CD78
    std::vector<int32_t> m_DisabledAreas;      // +0x9F8D8
    bool m_bAreasCount = true;
    bool m_bHasOverflowed = false;             // ours, to say it once
};
