#pragma once

#include <cstdint>
#include <vector>

#include "game/CActor.h"

/**
 * @brief What the states of people and enemies are told: by scripts, by hits, by each other. Retail's have no type information, so the
 * name is ours; the numbers are retail's.
 */
struct StateMessage
{
    // Of hits, with the DamageResult. 0x14019B5B0.
    static constexpr int32_t kHurt = 1; // also the last one
    static constexpr int32_t kGuardHeld = 2;
    static constexpr int32_t kGuardBroken = 3;
    static constexpr int32_t kStaggered = 4;

    // What became of a blow of its own, with the DamageResult: it has cost life, or has met a guard. 0x140199240.
    static constexpr int32_t kHasHit = 6;
    static constexpr int32_t kHasMetGuard = 7;

    static constexpr int32_t kBackToOwnState = 0x14; // 0x1401A5B60, when it has got over a hit
    static constexpr int32_t kTurnedBack = 0xA; // its blow has met a guard just in time: 0x14019A00F
    static constexpr int32_t kEndScript = 0x14;      // 0x1406E8BC0 and 0x1406E8840
    static constexpr int32_t kDies = 0x18;        // whatever life it has: 0x1401BCD30
    static constexpr int32_t kStartScript = 0x1D; // 0x14070B2B0 and 0x1407073E0
    static constexpr int32_t kAtWall = 0x23;      // with the CollisionHit: 0x140199400
    static constexpr int32_t kOutside = 0x3F;     // has left the area where it may go: 0x14019B090

    // Between the classes 41 and 42: the other one holds its guard from now on. 0x1402B7E30 and 0x1401DC5A0.
    static constexpr int32_t kOtherGuards = 0x45;
    static constexpr int32_t kMayFight = 0x47; // to the class 43, by a script: it has guarded long enough. 0x1401D1B40

    // Of a mark on it (ActionMarkers): it is broken, or its time is over. 0x140199A50 and 0x1401BC360.
    static constexpr int32_t kMarkIsBroken = 0x49;
    static constexpr int32_t kMarkIsOver = 0x4A;

    // The player speaks to somebody, with a SpokenTo; and it is over, whatever is still to be said. 0x1402FE7A0 and 0x1402FE720.
    static constexpr int32_t kSpokenTo = 0x4B;
    static constexpr int32_t kEndTalk = 0x4E;
    static constexpr int32_t kAfterTalk = 1; // the details of a kEndScript that a talk sends: 0x1402FE230

    // Somebody says a page, and is done with it; with the number of the motion for it (int32_t). 0x1401EF2D0.
    static constexpr int32_t kTalkMotion = 0x50;
    static constexpr int32_t kStandMotion = 0x51;

    static constexpr int32_t kNear = 0x3D; // from somebody within GetNearDistance, in every frame: 0x140199340

    // From somebody who is in the way, or into whom it has run; with a TouchDetails. 0x140199300 and 0x14019B050.
    static constexpr int32_t kTouched = 0x3E;

    // While a script leads, with a snow::ScriptAction.
    static constexpr int32_t kScriptStay = 0x55;
    static constexpr int32_t kScriptTurn = 0x56;
    static constexpr int32_t kScriptSeek = 0x57;
    static constexpr int32_t kScriptMotion = 0x58;

    CActor::Handle m_From;            // +0x00
    CActor::Handle m_To;              // +0x08
    int32_t m_Number = 0;             // +0x10
    float m_Delay = 0.0f;             // +0x14
    const void* m_pDetails = nullptr; // +0x18, only until it is handled; one with a delay has none
};

/** @brief The details of StateMessage::kTouched. */
struct TouchDetails
{
    bool m_bStops = false; // else it goes on beside the other one
};

/** @brief The details of StateMessage::kSpokenTo. */
struct SpokenTo
{
    int32_t m_Talk = -1;
    bool m_bTurns = true; // to the player, before a word is said. Retail's own state knows it, from the table of people
};

/** @brief Brings the messages. In retail the object at 0x14115B320, without type information; the name is ours. */
class StateMessages
{
public:
    static StateMessages& GetInstance(void);

    /** @brief At once, or after some seconds. 0x1402B3050 (read). */
    void Send(int32_t Number, const CActor& From, const CActor& To, const void* pDetails = nullptr, float Delay = 0.0f);

    /** @brief Brings those whose time has come. Whoever is gone or dead does not hear them: 0x1402B2E30 (read). */
    void Update(float Seconds);

    void Clear(void) noexcept { m_Waiting.clear(); }

private:
    static void Bring(const StateMessage& Message);

    std::vector<StateMessage> m_Waiting;
};
