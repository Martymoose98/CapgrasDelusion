#include "game/PathGraph.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>

using tp::K_MATH::CVector;

// ---- The file --------------------------------------------------------------------------------------------------------------------

/** @brief "CPFd", how many points there are, and where each begins, counted from the start of the file. */
struct PathFileHeader
{
    static constexpr char kMagic[4] = { 'C', 'P', 'F', 'd' };

    char m_Magic[4];
    uint32_t m_PointCount;
};

/** @brief The start of a point; the numbers of its neighbours follow. */
struct PathFilePoint
{
    CVector m_Position;
    float m_Radius;
    int32_t m_Number;
    uint32_t m_NeighbourCount;
};

static_assert(sizeof(PathFilePoint) == 24);

template <typename T>
static bool ReadAt(std::span<const uint8_t> Bytes, size_t Offset, T& Value) noexcept
{
    if (Offset > Bytes.size() || sizeof(T) > Bytes.size() - Offset)
    {
        return false;
    }

    memcpy(&Value, Bytes.data() + Offset, sizeof(T));

    return true;
}

PathGraph PathGraph::Read(std::span<const uint8_t> Bytes)
{
    PathFileHeader Header = {};

    if (!ReadAt(Bytes, 0, Header) || memcmp(Header.m_Magic, PathFileHeader::kMagic, sizeof(Header.m_Magic)) != 0 ||
        Header.m_PointCount > Bytes.size() / sizeof(uint32_t))
    {
        return {};
    }

    PathGraph Graph;

    for (uint32_t Index = 0; Index < Header.m_PointCount; ++Index)
    {
        uint32_t Offset = 0;
        PathFilePoint Source = {};

        if (!ReadAt(Bytes, sizeof(Header) + size_t{ Index } * sizeof(uint32_t), Offset) || !ReadAt(Bytes, Offset, Source))
        {
            return {};
        }

        Point& Target = Graph.m_Points.emplace_back(Point{ Source.m_Position, Source.m_Radius, Source.m_Number, {} });

        for (uint32_t Neighbour = 0; Neighbour < Source.m_NeighbourCount; ++Neighbour)
        {
            uint32_t Number = 0;

            if (!ReadAt(Bytes, size_t{ Offset } + sizeof(Source) + size_t{ Neighbour } * sizeof(uint32_t), Number) ||
                Number >= Header.m_PointCount)
            {
                return {};
            }

            Target.m_Neighbours.push_back(Number);
        }
    }

    return Graph;
}

// ---- Stretches -------------------------------------------------------------------------------------------------------------------

/** @brief In the order in which retail adds. */
static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_Y * Right.m_Y + Left.m_X * Right.m_X + Left.m_Z * Right.m_Z;
}

/**
 * @brief Measured from the middle, as Wild Magic does (0x1400A0730 and 0x1400A0A50, read): where two stretches meet, the last digit of the
 * distance says which one is nearer, and with other sums it would often be the other.
 */
PathGraph::Stretch PathGraph::Measure(uint32_t From, uint32_t To, const CVector& Place) const noexcept
{
    const CVector& Begin = m_Points[From].m_Position;
    const CVector& End = m_Points[To].m_Position;
    const CVector Middle = (Begin + End) * 0.5f;
    const CVector Way = End - Begin;
    const float Square = Dot(Way, Way);
    const CVector Direction = Square > 0.0f ? Way * (1.0f / std::sqrt(Square)) : CVector{ 0.0f, 0.0f, 1.0f };
    const float Half = Square > 0.0f ? Dot(End - Middle, Direction) : 0.0f;
    const CVector Nearest = Direction * std::clamp(Dot(Place - Middle, Direction), -Half, Half) + Middle;

    return { std::minmax(From, To), Nearest, std::sqrt(Dot(Nearest - Place, Nearest - Place)) };
}

bool PathGraph::HasLine(int32_t Number) const noexcept
{
    return std::any_of(m_Points.begin(), m_Points.end(), [Number](const Point& Entry) { return Entry.m_Number == Number; });
}

std::vector<PathGraph::Stretch> PathGraph::FindNearest(int32_t Number, const CVector& Place, size_t Count) const
{
    const auto IsStart = [Number](const Point& Entry) { return Entry.m_Number == Number; };
    const auto Start = std::find_if(m_Points.begin(), m_Points.end(), IsStart);

    if (Start == m_Points.end())
    {
        return {};
    }

    std::vector<Stretch> Found;
    std::vector<bool> IsKnown(m_Points.size());
    std::vector<uint32_t> Open = { static_cast<uint32_t>(Start - m_Points.begin()) };
    IsKnown[Open.front()] = true;

    while (!Open.empty())
    {
        const uint32_t From = Open.back();
        Open.pop_back();

        for (const uint32_t To : m_Points[From].m_Neighbours)
        {
            const Stretch Next = Measure(From, To, Place);
            const auto IsSame = [&Next](const Stretch& Entry) { return Entry.m_Points == Next.m_Points; };

            if (std::none_of(Found.begin(), Found.end(), IsSame))
            {
                Found.push_back(Next);
            }

            if (!IsKnown[To])
            {
                IsKnown[To] = true;
                Open.push_back(To);
            }
        }
    }

    std::sort(Found.begin(), Found.end(), [](const Stretch& Left, const Stretch& Right) { return Left.m_Distance < Right.m_Distance; });
    Found.resize(std::min(Found.size(), Count));

    return Found;
}

// ---- Ways ------------------------------------------------------------------------------------------------------------------------

static float GetFlatDistance(const CVector& From, const CVector& To) noexcept { return std::hypot(To.m_X - From.m_X, To.m_Z - From.m_Z); }

std::vector<uint32_t> PathGraph::FindWayBetween(uint32_t Start, uint32_t Goal) const
{
    static constexpr float kFar = std::numeric_limits<float>::max();

    /** @brief What is known of a point: how long the way to it is, and where that comes from. */
    struct Known
    {
        float m_Length = kFar;
        std::optional<uint32_t> m_Before;
        bool m_bIsDone = false;
    };

    const CVector End = m_Points[Goal].m_Position;
    std::vector<Known> All(m_Points.size());
    std::vector<uint32_t> Open = { Start };
    All[Start].m_Length = 0.0f;

    const auto GetGuess = [this, &All, &End](uint32_t Index)
    { return All[Index].m_Length + GetFlatDistance(m_Points[Index].m_Position, End); };

    while (!Open.empty())
    {
        const auto Best = std::min_element(Open.begin(), Open.end(),
                                           [&GetGuess](uint32_t Left, uint32_t Right) { return GetGuess(Left) < GetGuess(Right); });
        const uint32_t Current = *Best;
        Open.erase(Best);

        if (Current == Goal)
        {
            std::vector<uint32_t> Way;

            for (std::optional<uint32_t> Step = Goal; Step; Step = All[*Step].m_Before)
            {
                Way.insert(Way.begin(), *Step);
            }

            return Way;
        }

        All[Current].m_bIsDone = true;

        for (const uint32_t Next : m_Points[Current].m_Neighbours)
        {
            const float Length = All[Current].m_Length + GetFlatDistance(m_Points[Current].m_Position, m_Points[Next].m_Position);

            if (Length >= All[Next].m_Length || All[Next].m_bIsDone)
            {
                continue;
            }

            All[Next].m_Length = Length;
            All[Next].m_Before = Current;

            if (std::find(Open.begin(), Open.end(), Next) == Open.end())
            {
                Open.push_back(Next);
            }
        }
    }

    return {};
}

std::vector<PathGraph::Stretch> PathGraph::FindNearestOfAll(const CVector& Place) const
{
    // Each stretch is there from both of its ends, and both count: so these are the nearest two or three.
    static constexpr size_t kMost = 5;

    const auto IsNearer = [](const Stretch& Left, const Stretch& Right) { return Left.m_Distance < Right.m_Distance; };
    std::vector<Stretch> Near;

    for (uint32_t From = 0; From < m_Points.size(); ++From)
    {
        for (const uint32_t To : m_Points[From].m_Neighbours)
        {
            const Stretch Next = Measure(From, To, Place);

            if (Near.size() < kMost)
            {
                Near.push_back(Next);
            }
            else if (const auto Farthest = std::max_element(Near.begin(), Near.end(), IsNearer); IsNearer(Next, *Farthest))
            {
                *Farthest = Next;
            }
        }
    }

    // Where two stretches meet they are equally near, and then retail's way of sorting decides which one it is.
    for (size_t Index = 0; Index < Near.size(); ++Index)
    {
        for (size_t Other = Index + 1; Other < Near.size(); ++Other)
        {
            if (IsNearer(Near[Other], Near[Index]))
            {
                std::swap(Near[Index], Near[Other]);
            }
        }
    }

    return Near;
}

std::vector<uint32_t> PathGraph::FindWay(const CVector& Place, uint32_t Goal, const IsFree& Free) const
{
    const std::vector<Stretch> Near = FindNearestOfAll(Place);

    if (Near.empty() || Goal >= m_Points.size())
    {
        return {};
    }

    const auto FirstFree = std::find_if(Near.begin(), Near.end(), [&Place, &Free](const Stretch& Entry)
                                        { return Free(Place, Entry.m_Nearest) && Free(Entry.m_Nearest, Place); });
    const auto [First, Second] = (FirstFree != Near.end() ? *FirstFree : Near.front()).m_Points;
    const auto GetDistance = [this, &Place](uint32_t Index) { return tp::K_MATH::GetLength(m_Points[Index].m_Position - Place); };
    const bool IsFirst = GetDistance(First) <= GetDistance(Second);
    const uint32_t Start = IsFirst ? First : Second;
    const uint32_t Other = IsFirst ? Second : First;

    // Whoever stands nearest to the goal of all points has no way to go.
    if (Start == Goal)
    {
        return {};
    }

    // Whoever stands between the two goes along there, and not back to the nearer one first.
    std::vector<uint32_t> Way = FindWayBetween(Start, Goal);

    if (Way.size() > 1 && Way[1] != Other)
    {
        Way.insert(Way.begin(), Other);
    }

    return Way;
}
