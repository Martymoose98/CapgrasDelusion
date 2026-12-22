#pragma once

#include <array>
#include <cfloat>
#include <cstdint>
#include <span>

#include "libtp/math/KMath.h"

namespace tp::K_MATH
{

/** @brief A box along the axes; a new one holds nothing. Ours. */
struct BoundingBox
{
    static constexpr uint32_t kCornerCount = 8;

    CVector m_Min = { FLT_MAX, FLT_MAX, FLT_MAX };
    CVector m_Max = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

    bool IsEmpty(void) const noexcept { return m_Min.m_X > m_Max.m_X || m_Min.m_Y > m_Max.m_Y || m_Min.m_Z > m_Max.m_Z; }

    std::array<CVector, kCornerCount> GetCorners(void) const noexcept;

    void Add(const CVector& Point) noexcept;
    void Add(const BoundingBox& Other) noexcept;
};

/** @brief The box round some points after a matrix has moved them. */
BoundingBox MakeBox(std::span<const CVector> Points, const CMatrix& Matrix) noexcept;

} // namespace tp::K_MATH
