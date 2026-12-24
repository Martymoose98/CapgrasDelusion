#pragma once

#include <cstdint>
#include <vector>

#include "libtp/effect_lib/CEffect.h"
#include "libtp/math/KMath.h"

class CActorModelBase;

/**
 * @brief Effects that go along with an actor, by their numbers: how enemies and bosses show that they gather strength, burn or glow. In
 * retail a list in every CActor (+0x288); the name is ours. An effect ends when its actor does.
 */
class OwnEffects
{
public:
    // Places that every actor has, beside the numbered ones of its model: 0x140154630 (read).
    static constexpr int32_t kAtFeet = -1;
    static constexpr int32_t kAtWaist = -2;
    static constexpr int32_t kAnywhere = -99; // for Remove

    OwnEffects(void) = default;
    ~OwnEffects(void);

    OwnEffects(const OwnEffects&) = delete;
    OwnEffects& operator=(const OwnEffects&) = delete;

    /**
     * @brief 0x1400DF3F0 (read). One that is there already at the same place goes on instead.
     * @param Color as the eye sees it
     */
    void Add(const CActorModelBase& Whose, uint32_t Number, int32_t Part, const tp::K_MATH::CVector& Color = { 1.0f, 1.0f, 1.0f },
             float Size = 1.0f);

    /** @brief 0x1400E2DB0 (read at its callers). It bears nothing more, and what is there fades. */
    void Remove(uint32_t Number, int32_t Part = kAnywhere) noexcept;
    void RemoveAll(void) noexcept;

    /** @brief Once a frame, when the actor has gone its way. */
    void Update(const CActorModelBase& Whose) noexcept;

private:
    struct Entry
    {
        uint32_t m_Number; // +0x00
        int32_t m_Part;    // +0x04
        tp::effect_lib::CEffectHandle m_Effect;
    };

    static tp::K_MATH::CMatrix GetPlace(const CActorModelBase& Whose, int32_t Part) noexcept;

    std::vector<Entry> m_Entries;
};
