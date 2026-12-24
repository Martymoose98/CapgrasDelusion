#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "libtp/tanda/ResTanda.h"

namespace tp::tanda
{

/**
 * @brief Cuts the area inside an outline into triangles, which may have corners that point inwards. Each has the numbers of three corners.
 * An outline that crosses or touches itself gets as good a picture as is possible. In place of 0x14005F860, whose way was not read: one
 * corner after the other goes that has nothing of the rest in its triangle.
 */
std::vector<std::array<size_t, 3>> CutIntoTriangles(std::span<const Vector2> Outline);

} // namespace tp::tanda
