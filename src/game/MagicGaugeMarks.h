#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "game/AttackKey.h"

/**
 * @brief The marks on the gauge of the magic power: one at what the magic costs that was used last, or, while one is charged, one at what is
 * left after each further step. Those of CNierMagicGauge from +0xB8 on, 0x1400B7930 (read).
 */
class MagicGaugeMarks
{
public:
    static constexpr size_t kCount = 8;

    using Marks = std::array<std::optional<float>, kCount>; // where they are: 1 is the end of the longest bar there is

    struct State
    {
        snow::Wish m_Last = snow::Wish::None; // which magic the player has begun last
        float m_Cost = 0.0f;                  // that one's, for its first step
        float m_Power = 0.0f;
        float m_MostPower = 0.0f;
        float m_SetAside = 0.0f; // for the one that is charged
        float m_StepCost = 0.0f;
        int32_t m_Steps = 0;        // how many it can have; 0 while none is charged, and for those that have none
        float m_Length = 1.0f;      // of the whole bar
        bool m_bIsNewLength = false;
    };

    /** @brief One frame. */
    void Update(const State& Now) noexcept;

    const Marks& Get(void) const noexcept { return m_Marks; }

private:
    /** @brief The blast costs little for each shot and has no mark: the one from before stays. */
    static bool IsBlast(snow::Wish Which) noexcept { return Which == snow::Wish::FirstMagic; }

    void PlaceSteps(const State& Now) noexcept;
    void PlaceCost(const State& Now) noexcept;

    Marks m_Marks;
    std::array<float, kCount> m_Places = {};  // +0x10 of each: also of those that are not to be seen, for power comes back
    snow::Wish m_Which = snow::Wish::None;    // +0x180
    float m_CostOfWhich = 0.0f;
    float m_PowerBefore = 0.0f;               // +0x184
    bool m_bHasSteps = false;                 // +0xB8
};
