#include "game/Destinations.h"

#include <algorithm>

Destinations& Destinations::GetInstance(void)
{
    static Destinations s_Instance;

    return s_Instance;
}

Destinations::Destination& Destinations::Take(int32_t Quest)
{
    Reset(Quest);

    Destination& New = m_All.emplace_back();
    New.m_Quest = Quest;

    return New;
}

void Destinations::Set(int32_t Quest, const tp::K_MATH::CVector& Place) { Take(Quest).m_Place = Place; }

void Destinations::Set(int32_t Quest, const CActor& Whom) { Take(Quest).m_Whom = Whom.GetHandle(); }

void Destinations::Reset(int32_t Quest) noexcept
{
    std::erase_if(m_All, [Quest](const Destination& Known) { return Known.m_Quest == Quest; });
}

std::optional<tp::K_MATH::CVector> Destinations::Find(int32_t Quest) const noexcept
{
    const auto Found = std::ranges::find(m_All, Quest, &Destination::m_Quest);

    if (Found == m_All.end())
    {
        return std::nullopt;
    }

    if (!Found->m_Whom.has_value())
    {
        return Found->m_Place;
    }

    const CActor* const pWhom = CActor::Find(*Found->m_Whom);

    return pWhom != nullptr ? std::optional(pWhom->GetWaist()) : std::nullopt;
}
