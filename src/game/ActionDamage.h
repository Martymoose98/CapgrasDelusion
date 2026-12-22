#pragma once

#include <vector>

#include "game/DamageInfo.h"
#include "game/FightCommands.h"

namespace snow
{

struct AttackStrength;

/** @brief One hit of an action while it lasts. Class name from RTTI (vtable 0x140C19280). */
class ActionDamageObject
{
public:
    explicit ActionDamageObject(const command::DamageHit& Command) noexcept : m_pCommand(&Command) {}

    const command::DamageHit& GetCommand(void) const noexcept { return *m_pCommand; }

    /** @brief A new hit for this frame. 0x140537470 (read). @param SharedBlow the number of its group's blow, 0 for none yet */
    void Update(const ActorActionBody& Attacker, uint32_t SharedBlow, float Seconds);

    uint32_t GetBlow(void) const noexcept { return m_Blow; }

    /** @brief What the row says about a hit; not where it is, whose, and whom it meets. A part of 0x140371D40 (read). */
    static DamageInfo MakeHit(const command::DamageHitSpec& Spec, const AttackStrength& Strength) noexcept;

private:
    const command::DamageHit* m_pCommand; // +0x20 to +0x30; the file stays
    uint32_t m_Blow = 0;                  // +0x9C
    float m_TimeBefore = 0.0f;            // +0xA4
    float m_Time = 0.0f;                  // +0xA8
};

/** @brief The hits of what an actor is doing. At +0x607B8 of it; the name is ours. */
class ActionDamageList
{
public:
    /** @brief 0x140537B50 (read). */
    void Add(const command::DamageHit& Command) { m_Hits.emplace_back(Command); }

    /** @brief All when it is not above 0. 0x140561D30 (read). */
    void End(int32_t Id) noexcept;

    /** @brief An action is over, and with it the hits that are not for the whole state. */
    void EndAction(void) noexcept;
    void EndState(void) noexcept;

    /** @brief Once a frame: each puts a hit into DamageMan's list. 0x140537170 (read). */
    void Update(const ActorActionBody& Attacker, float Seconds);

private:
    /** @brief The blow that the hits of one group and kind share. */
    struct Group
    {
        command::DamageHitSpec::Kind m_Kind;
        int32_t m_Number;
        uint32_t m_Blow;
    };

    std::vector<ActionDamageObject> m_Hits;
    std::vector<Group> m_Groups; // +0x2068
};

/** @brief Where the place of an action is now. 0x140619A00 (read), but for its floor and for what stays where it was. */
tp::K_MATH::CMatrix GetActionPlace(const ActorActionBody& Actor, const command::ActionPlace& Place) noexcept;

} // namespace snow
