#pragma once

#include <cstdint>
#include <vector>

#include "libtp/effect_lib/EffectMath.h"

namespace tp::effect_lib
{

/** @brief The last few points of something; the oldest falls out. Class name from RTTI, where it is a template of type and length. */
class CRingBuff
{
public:
    /** @brief Empties it. @param Capacity at least 1. */
    void Reset(uint32_t Capacity);
    void Add(const Vector4& Value) noexcept;

    /** @brief In the place of one that is there. @param Back 0 for the newest. */
    void Replace(uint32_t Back, const Vector4& Value) noexcept;

    uint32_t GetCount(void) const noexcept { return m_Count; }

    /** @brief @param Number 0 for the oldest. */
    const Vector4& Get(uint32_t Number) const noexcept;
    const Vector4& GetNewest(void) const noexcept { return Get(m_Count - 1); }

private:
    std::vector<Vector4> m_Values;
    uint32_t m_Next = 0;
    uint32_t m_Count = 0;
};

} // namespace tp::effect_lib
