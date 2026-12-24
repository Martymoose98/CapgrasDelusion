#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "game/CActor.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief One thing that a script makes the player do. From the first until EndScriptMode the hands count for nothing. Retail keeps it at
 * +0x6B784 of the player; made by 0x1406E34B0 (read), taken by 0x1406CC460. The names are ours.
 */
struct ScriptAction
{
    /** @brief Retail's numbers, and the commands that ask for them. */
    enum class Kind : int32_t
    {
        None = 0,       // _EndUniqueActorScriptMode
        Stand = 1,      // _StartUniqueActorScriptMode, _SetUniqueActorScriptActionStay
        Look = 2,       // _SetUniqueActorScriptActionLook, ...Turn: turns round on the spot
        Seek = 3,       // _SetUniqueActorScriptActionSeek: walks to a place
        PlayMotion = 4, // _SetUniqueActorScriptActionSetMotion
    };

    /** @brief _SetPlayerNextScriptActionArriveMode. +0x40. */
    enum class Arrival : int32_t
    {
        OnTheSpot = 0, // the last centimetres it slides
        Near = 1,      // it stays where it has come to a stop
    };

    /** @brief What the player has to do with a talk that has begun while a script leads them. +0xA4. */
    enum class Talk : int32_t
    {
        None = 0,
        Speaks = 1,
        Listens = 2,
    };

    Kind m_Kind = Kind::None;
    bool m_bRuns = false;       // +0x00: to walk somewhere, or to run
    int32_t m_Count = 0;        // +0x00 of a motion: so often; 0 without an end, below 0 so often and then its last pose stays
    float m_Yaw = 0.0f;         // +0x04, radians, to look
    float m_StartFrame = 0.0f;  // +0x04 of a motion
    float m_BlendFrames = 8.0f; // +0x94 of it
    tp::K_MATH::CVector m_Goal; // +0x10
    std::string m_Motion;       // +0x50; if there is an action of that name it is played instead
    float m_SpeedRate = 1.0f;   // +0x38
    int32_t m_SpeedMode = 0;    // +0x3C, _SetPlayerNextScriptActionSpeedMode: only the action files ask for it (command 41)
    Arrival m_Arrival = Arrival::OnTheSpot;
    float m_Ignored = -1.0f;            // +0x44, _SetPlayerNextScriptActionIgnoreParam: metres or degrees that are near enough already
    std::function<void(void)> m_OnDone; // +0x28, called once, when it is there or the motion is over
    Talk m_Talk = Talk::None;
    CActor::Handle m_TalkPartner;       // +0xA8
};

} // namespace snow
