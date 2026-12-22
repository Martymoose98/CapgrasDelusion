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

    static constexpr int32_t kBackToOwnState = 0x14; // 0x1401A5B60, when it has got over a hit
    static constexpr int32_t kEndScript = 0x14;      // 0x1406E8BC0 and 0x1406E8840
    static constexpr int32_t kStartScript = 0x1D; // 0x14070B2B0 and 0x1407073E0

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
