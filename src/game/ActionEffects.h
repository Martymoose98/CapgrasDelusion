#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "game/ActorEffects.h"
#include "libtp/fwk/ActionCommandExecutor.h"

namespace snow
{

namespace command
{

/** @brief When an effect of an action has to end, if it does not do so by itself. */
enum class EffectLife : uint8_t
{
    Action = 0,
    State = 1,
    Own = 2,
};

/** @brief Starts an effect: 0x14067B520 (read). */
struct Effect
{
    static constexpr uint32_t kType = 137;

    uint32_t m_Type;
    int32_t m_Tag; // for StopEffect
    EffectLife m_Life;
    uint8_t m_Unused09[3];
    EffectPlace m_Place;
    EffectLook m_Look;
};

static_assert(offsetof(Effect, m_Look) == 100);

/** @brief The same for the book, which the action leads. 0x1406785D0 (read). */
struct EffectOfBook
{
    static constexpr uint32_t kType = 172;

    uint32_t m_Type;
    int32_t m_Tag;
    EffectLife m_Life;
    uint8_t m_Unused09[3];
    EffectPlace m_Place;
    uint8_t m_bAlways; // +0x64, also when the action does not lead it
    uint8_t m_Unused65[3];
    EffectLook m_Look;
};

static_assert(offsetof(EffectOfBook, m_Look) == 104);

/** @brief Starts the effect that a set has for the ground: dust, splashes, grass. 0x14067BDC0 and 0x140668B10 (read). */
struct EffectOfGround
{
    static constexpr uint32_t kType = 139;

    uint32_t m_Type;
    int32_t m_Tag;
    EffectLife m_Life;
    uint8_t m_Unused09[3];
    EffectPlace m_Place;
    uint8_t m_bNotInAir;    // +0x64
    uint8_t m_bNeedsFloor;  // +0x65
    uint8_t m_bNotOfFeet;   // +0x66, also in maps whose script has switched off the effects of feet
    uint8_t m_Unused67;     //
    float m_FloorAbove;     // +0x68
    float m_FloorDepth;     // +0x6C
    uint8_t m_bLooksForFloor; // +0x70, at the place of the effect; else what the actor stands on counts
    uint8_t m_Unused71[3];
    tp::fnd::RelPtr<char> m_Set; // +0x74, "nier010_foot_eff_land"
};

static_assert(offsetof(EffectOfGround, m_Set) == 0x74);

/** @brief Ends effects that commands before have started. 0x14067B680 (read). */
struct StopEffect
{
    static constexpr uint32_t kType = 140;

    uint32_t m_Type;
    int32_t m_Tag; // below 0 for all
};

} // namespace command

/**
 * @brief The effects that an action has started, or a state: when that is over they bear nothing more, and fade. In retail
 * snow::command::Effect::Work (vtable 0x140C23B60).
 */
class EffectWork
{
public:
    EffectWork(void) = default;

    /** @brief 0x140561850 (read), but for its limits of 8 tags with 32 effects each. */
    void Add(int32_t Tag, tp::effect_lib::CEffectHandle Effect);

    /** @brief 0x140561E50 (read). */
    void Stop(int32_t Tag) noexcept;

    /** @brief 0x1405621C0 (read). */
    void StopAll(void) noexcept;

private:
    struct Entry
    {
        int32_t m_Tag;
        tp::effect_lib::CEffectHandle m_Effect;
    };

    std::vector<Entry> m_Entries;
};

/** @brief Puts the commands for effects into the table by type. */
void AddEffectCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

} // namespace snow
