#include "game/WayTrail.h"

#include <algorithm>
#include <cmath>

#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

static float GetDistanceOnGround(const CVector& From, const CVector& To) noexcept
{
    return sqrtf((To.m_X - From.m_X) * (To.m_X - From.m_X) + (To.m_Z - From.m_Z) * (To.m_Z - From.m_Z));
}

/** @brief 0x140183730 (read): three metres up or down are nothing, what is more counts four times. */
static float GetWeighedDistance(const CVector& From, const CVector& To) noexcept
{
    static constexpr float kFree = 3.0f;
    static constexpr float kWeight = 4.0f;

    const float Height = std::max(fabsf(To.m_Y - From.m_Y) - kFree, 0.0f) * kWeight;
    const float OnGround = GetDistanceOnGround(From, To);

    return sqrtf(OnGround * OnGround + Height * Height);
}

void WayTrail::Begin(const CVector& Place) noexcept
{
    m_Places.Clear();

    for (int32_t Index = 0; Index < kPlaces; ++Index)
    {
        m_Places.Add(Place);
    }

    m_Last = Place;
    m_Mode = Mode::ToTarget;
    m_ModeTime = 0.0f;
    m_Place = kNoPlace;
}

bool WayTrail::Add(const CVector& Place, float Least) noexcept
{
    if (tp::K_MATH::GetLength(Place - m_Last) <= Least)
    {
        return false;
    }

    m_Places.Add(Place);
    m_Last = Place;
    m_Place = m_Place >= 0 ? m_Place - 1 : m_Place;

    return true;
}

void WayTrail::SetMode(Mode New) noexcept
{
    if (m_Mode != New)
    {
        m_Mode = New;
        m_ModeTime = 0.0f;
        m_Place = kNoPlace;
    }
}

CVector WayTrail::Get(int32_t Index) const noexcept { return m_Places.Get(std::min(std::max(Index, 0), m_Places.GetCount() - 1)); }

int32_t WayTrail::FindNearest(const CVector& Place, float HeightWeight) const noexcept
{
    int32_t Nearest = kNoPlace;
    float Least = 999999.0f;

    for (int32_t Index = 0; Index < m_Places.GetCount(); ++Index)
    {
        const CVector Way = m_Places.Get(Index) - Place;
        const float Distance = tp::K_MATH::GetLength({ Way.m_X, Way.m_Y * HeightWeight, Way.m_Z });

        if (Distance < Least)
        {
            Nearest = Index;
            Least = Distance;
        }
    }

    return Nearest;
}

/** @brief The nearest place from a number on, or behind it the first one that is not reached yet. 0x1401837E0 (read). */
int32_t WayTrail::FindOnwards(const CVector& From, int32_t First, CVector& Target) const noexcept
{
    const int32_t Count = m_Places.GetCount();
    int32_t Nearest = kNoPlace;
    float Least = 1e17f;

    for (int32_t Index = First; Index < Count; ++Index)
    {
        const float Distance = GetWeighedDistance(From, m_Places.Get(Index));

        if (Distance < Least)
        {
            Nearest = Index;
            Least = Distance;
        }
    }

    if (Nearest < 0 || Least > kThere)
    {
        return Nearest;
    }

    while (Nearest < Count - 2)
    {
        Target = m_Places.Get(++Nearest);
        Least = GetWeighedDistance(From, Target);

        if (Least > kThere)
        {
            return Nearest;
        }
    }

    return kNoPlace;
}

WayTrail::Way WayTrail::Find(const CVector& From, float Above, CVector& Target, const IsBlocked& IsBetween) noexcept
{
    const CVector Eyes = From + CVector{ 0.0f, Above, 0.0f };

    if (m_Mode == Mode::Along)
    {
        if (m_Place >= 0)
        {
            Target = m_Places.Get(m_Place);
        }

        if (m_Place < 0 || GetDistanceOnGround(Eyes, Target) < kThere)
        {
            m_Place = FindOnwards(Eyes, m_Place + 1, Target);
        }

        return m_Place >= 0 ? Way::ByPlace : Way::None;
    }

    if (!IsBetween(Eyes, Target))
    {
        m_Place = kNoPlace;
        return Way::Straight;
    }

    const int32_t Last = m_Places.GetCount() - 1;

    for (int32_t Index = Last; Index >= std::max(m_Place, 0); --Index)
    {
        if (const CVector Place = m_Places.Get(Index); !IsBetween(Eyes, Place))
        {
            m_Place = tp::K_MATH::GetLength(Place - From) <= kThere && Index != Last ? Index + 1 : Index;
            Target = Place;
            return Way::ByPlace;
        }
    }

    m_Place = kNoPlace;

    return Way::None;
}
