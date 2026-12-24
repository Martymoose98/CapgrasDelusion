#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/CActor.h"
#include "libtp/fnd/RelPtr.h"

namespace snow
{

/** @brief The payload of battle_status_app.bxon in param/xon/player_param. The type name and id are the file's; the fields' names are ours. */
struct BattleStatusSetting
{
    static constexpr uint32_t kTypeId = 0xBCC58989;

    /** @brief A ball before the player, as the camera looks: whoever is in it and in sight counts. */
    struct Ball
    {
        float m_Center[3];
        float m_Radius;
        float m_Seconds; // for so long at least the state stays
    };

    float m_CalmSeconds;              // without anybody, until it is over
    float m_Angles[2];                // radians: only beyond them, and
    float m_Heights[2];               // so many metres up or down, is a floor something in the way. Both for one above, then for one below
    tp::fnd::RelPtr<char> m_Music[3]; // by BattleStatus::State
    Ball m_Near;                      // +0x20, State::Near
    Ball m_Battle;                    // +0x34, State::Battle
};

static_assert(offsetof(BattleStatusSetting, m_Near) == 0x20 && sizeof(BattleStatusSetting) == 72);

/** @brief Whether there is a fight. At 0x142B62C20, without type information; the name is ours, after its settings. */
class BattleStatus
{
public:
    enum class State : uint8_t
    {
        None = 0,
        Near = 1, // an enemy is not far away
        Battle = 2,
    };

    static BattleStatus& GetInstance(void);

    /** @brief 0x14065D630 (read), but for what ends it at once. @param pSetting null for none: then there is never a fight */
    void Update(const BattleStatusSetting* pSetting, const CActor* pPlayer, float Seconds);

    /** @brief An enemy that the player has hit, or was hit by, counts wherever the balls reach. 0x14065D240 (read). */
    void Meet(const CActor& Enemy, const BattleStatusSetting* pSetting);

    /** @brief _SetBattleField: a fight, whoever is there, until a script takes it back. 0x1406F6DB0 with 0x14065D460 (read). */
    void SetForced(bool IsForced, const BattleStatusSetting* pSetting);

    /** @brief It stays as it is, until a script lets it go on. _SetPauseBattleStatusUpdate, 0x1406FEBE0 (read). +0x18. */
    void SetHeld(bool Value) noexcept { m_bIsHeld = Value; }

    /** @brief At the end of a map. What a script has forced stays. 0x14065D5E0 (read). */
    void Clear(void) noexcept;

    /** @brief 0x14065D5C0 (read). */
    State GetState(void) const noexcept { return m_State; }
    bool IsForced(void) const noexcept { return m_bIsForced; }

private:
    void Change(State New, const BattleStatusSetting& Setting);

    bool m_bIsForced = false;          // 0x144358618
    bool m_bIsHeld = false;            // +0x18
    State m_State = State::None;       // +0x08
    float m_HoldSeconds = 0.0f;        // +0x0C
    float m_CalmSeconds = 0.0f;        // +0x10
    std::vector<CActor::Handle> m_Met; // +0x40
};

} // namespace snow
