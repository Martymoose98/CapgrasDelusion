#include "game/ShineAreas.h"

#include <algorithm>

#include "game/ActorMan.h"
#include "game/CActorVehicle.h"
#include "game/ScriptCallbacks.h"

ShineAreas& ShineAreas::GetInstance(void)
{
    static ShineAreas s_Instance;

    return s_Instance;
}

void ShineAreas::Set(int32_t Area, float Rate)
{
    const auto Known = std::find_if(m_Areas.begin(), m_Areas.end(), [Area](const Shine& Next) { return Next.m_Area == Area; });

    if (Known != m_Areas.end())
    {
        Known->m_Rate = Rate;
        return;
    }

    // The last one comes first.
    m_Areas.insert(m_Areas.begin(), { Area, Rate });
}

void ShineAreas::Remove(int32_t Area) noexcept
{
    std::erase_if(m_Areas, [Area](const Shine& Next) { return Next.m_Area == Area; });
}

void ShineAreas::Clear(void) noexcept
{
    m_Areas.clear();
    m_bIsReversed = false;
}

void ShineAreas::Update(float Seconds) const
{
    if (m_Areas.empty())
    {
        return;
    }

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        auto* const pBody = dynamic_cast<CActorVehicle*>(Actor.get());

        if (pBody == nullptr || !pBody->IsAlive())
        {
            continue;
        }

        const tp::K_MATH::CVector Place = pBody->GetPosition();
        const auto Found = std::find_if(m_Areas.begin(), m_Areas.end(), [&Place](const Shine& Next)
                                        { return ScriptCallbacks::GetInstance().IsInside(Next.m_Area, Place); });
        const bool IsInArea = Found != m_Areas.end();

        if (IsInArea != m_bIsReversed)
        {
            pBody->Burn(Seconds * (IsInArea ? Found->m_Rate : m_Areas.front().m_Rate));
        }
    }
}
