#include "game/PathSounds.h"

#include <algorithm>
#include <cmath>
#include <cstring>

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
    float m_Radius_maybe;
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

        Point& Target = Graph.m_Points.emplace_back(Point{ Source.m_Position, Source.m_Number, {} });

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

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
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
            const CVector Way = m_Points[To].m_Position - m_Points[From].m_Position;
            const float Length = Dot(Way, Way);
            const float Share = Length > 0.0f ? std::clamp(Dot(Place - m_Points[From].m_Position, Way) / Length, 0.0f, 1.0f) : 0.0f;
            const CVector Nearest = m_Points[From].m_Position + Way * Share;
            const std::pair<uint32_t, uint32_t> Points = std::minmax(From, To);
            const auto IsSame = [&Points](const Stretch& Entry) { return Entry.m_Points == Points; };

            if (std::none_of(Found.begin(), Found.end(), IsSame))
            {
                Found.push_back({ Points, Nearest, std::sqrt(Dot(Place - Nearest, Place - Nearest)) });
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

// ---- The sound -------------------------------------------------------------------------------------------------------------------

void PathSound::Update(const PathGraph& Graph, const CVector& Listener)
{
    std::vector<PathGraph::Stretch> Nearest = Graph.FindNearest(m_Line, Listener, m_Emitters.size());

    const auto Place = [](Emitter& Target, const PathGraph::Stretch& Where)
    {
        Target.m_Stretch = Where.m_Points;

        if (Target.m_Sound)
        {
            CAudioMan::GetInstance().SetPosition(Target.m_Sound, Where.m_Nearest);
        }
        else
        {
            Target.m_Sound = CAudioMan::GetInstance().PlaySe(Target.m_Number, &Where.m_Nearest);
        }
    };

    // Whoever is on one of them already stays there; the others take what is left.
    std::vector<Emitter*> Free;

    for (Emitter& Entry : m_Emitters)
    {
        const auto IsHere = [&Entry](const PathGraph::Stretch& Where) { return Entry.m_Stretch == Where.m_Points; };
        const auto Found = std::find_if(Nearest.begin(), Nearest.end(), IsHere);

        if (Found != Nearest.end())
        {
            Place(Entry, *Found);
            Nearest.erase(Found);
        }
        else
        {
            Free.push_back(&Entry);
        }
    }

    for (size_t Index = 0; Index < std::min(Free.size(), Nearest.size()); ++Index)
    {
        Place(*Free[Index], Nearest[Index]);
    }
}

void PathSound::Stop(void)
{
    for (Emitter& Entry : m_Emitters)
    {
        CAudioMan::GetInstance().Stop(Entry.m_Sound, 0.0f);
        Entry = { Entry.m_Number, {}, {} };
    }
}
