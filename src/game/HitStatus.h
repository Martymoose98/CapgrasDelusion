#pragma once

#include <cstdint>

#include "game/FightCommands.h"

namespace snow
{

/** @brief What a hit may do to the player: the 14 bits of the command DamageHitStatus, read in 0x1406C7B90. The names are ours. */
enum HitAnswer : uint32_t
{
    HitAnswer_IsHit = 0x1, // without it the hit goes through the player
    HitAnswer_LosesLife = 0x2,
    HitAnswer_LosesGuard = 0x4,
    HitAnswer_ReelsLight = 0x8,
    HitAnswer_ReelsMiddle = 0x10,
    HitAnswer_ReelsHeavy = 0x20,
    HitAnswer_IsThrown = 0x40,
    HitAnswer_IsPushed = 0x80,
    HitAnswer_Blurs_maybe = 0x100, // 0x1406A8B00
    HitAnswer_Bleeds = 0x800,
    HitAnswer_Rumbles_maybe = 0x1000, // 0x1406A8BE0
    HitAnswer_ShakesCamera = 0x2000,
    HitAnswer_All = 0x3FFF,
};

/** @brief The answer that goes with the action or the state that is on. +0x6B708 of the player. */
class HitStatus
{
public:
    using Scope = command::DamageHitStatus::Scope;

    /** @brief In 0x14067B360 (read). */
    void Set(const command::DamageHitStatus& Command) noexcept
    {
        static constexpr float kSecondsPerFrame = 1.0f / 60.0f; // 0x140ABDC14

        m_Answers = Command.m_Answers & HitAnswer_All;
        m_Scope = Command.m_Scope;
        m_SecondsLeft = Command.m_Frames * kSecondsPerFrame;
        m_bEnds = Command.m_Frames > 0.0f;
    }

    /** @brief The action is over, or the state and the action with it. */
    void End(Scope Until) noexcept
    {
        if (Until == Scope::State || m_Scope == Scope::Action)
        {
            m_Answers = HitAnswer_All;
        }
    }

    void Update(float Seconds) noexcept
    {
        m_SecondsLeft -= Seconds;

        if (m_bEnds && m_SecondsLeft <= 0.0f)
        {
            m_Answers = HitAnswer_All;
            m_bEnds = false;
        }
    }

    uint32_t Get(void) const noexcept { return m_Answers; }

private:
    uint32_t m_Answers = HitAnswer_All;
    Scope m_Scope = Scope::Action;
    float m_SecondsLeft = 0.0f;
    bool m_bEnds = false; // no use of the command in the game's files names a time: those stay until their scope is over (inferred)
};

} // namespace snow
