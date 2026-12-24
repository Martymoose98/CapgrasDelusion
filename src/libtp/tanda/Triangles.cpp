#include "libtp/tanda/Triangles.h"

#include <numeric>

namespace tp::tanda
{

/** @brief Twice the area of a triangle, below 0 if its corners go round the other way. */
static float GetTurn(const Vector2& A, const Vector2& B, const Vector2& C) noexcept
{
    return (B.m_X - A.m_X) * (C.m_Y - A.m_Y) - (C.m_X - A.m_X) * (B.m_Y - A.m_Y);
}

static float GetTwiceTheArea(std::span<const Vector2> Outline) noexcept
{
    float Sum = 0.0f;

    for (size_t Index = 0; Index < Outline.size(); ++Index)
    {
        const Vector2& Next = Outline[(Index + 1) % Outline.size()];
        Sum += Outline[Index].m_X * Next.m_Y - Next.m_X * Outline[Index].m_Y;
    }

    return Sum;
}

/** @brief A corner that stands out, with nothing of the outline inside its triangle. */
static bool IsEar(std::span<const Vector2> Outline, std::span<const size_t> Left, size_t Place, float Around) noexcept
{
    const size_t Before = Left[(Place + Left.size() - 1) % Left.size()];
    const size_t Here = Left[Place];
    const size_t After = Left[(Place + 1) % Left.size()];
    const Vector2& A = Outline[Before];
    const Vector2& B = Outline[Here];
    const Vector2& C = Outline[After];

    if (GetTurn(A, B, C) * Around <= 0.0f)
    {
        return false;
    }

    for (const size_t Other : Left)
    {
        const Vector2& Point = Outline[Other];
        const bool IsInside =
            GetTurn(A, B, Point) * Around > 0.0f && GetTurn(B, C, Point) * Around > 0.0f && GetTurn(C, A, Point) * Around > 0.0f;

        if (Other != Before && Other != Here && Other != After && IsInside)
        {
            return false;
        }
    }

    return true;
}

std::vector<std::array<size_t, 3>> CutIntoTriangles(std::span<const Vector2> Outline)
{
    static constexpr size_t kCorners = 3;

    std::vector<std::array<size_t, 3>> Triangles;
    std::vector<size_t> Left(Outline.size());
    std::iota(Left.begin(), Left.end(), size_t(0));
    const float Around = GetTwiceTheArea(Outline) < 0.0f ? -1.0f : 1.0f;

    while (Left.size() > kCorners)
    {
        size_t Place = 0;

        while (Place < Left.size() && !IsEar(Outline, Left, Place, Around))
        {
            ++Place;
        }

        // No corner is left that stands out: the rest has no area, or crosses itself. Such a corner goes without a triangle.
        if (Place == Left.size())
        {
            Left.erase(Left.begin());
            continue;
        }

        Triangles.push_back({ Left[(Place + Left.size() - 1) % Left.size()], Left[Place], Left[(Place + 1) % Left.size()] });
        Left.erase(Left.begin() + static_cast<std::ptrdiff_t>(Place));
    }

    if (Left.size() == kCorners && GetTurn(Outline[Left[0]], Outline[Left[1]], Outline[Left[2]]) * Around > 0.0f)
    {
        Triangles.push_back({ Left[0], Left[1], Left[2] });
    }

    return Triangles;
}

} // namespace tp::tanda
