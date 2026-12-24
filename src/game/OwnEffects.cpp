#include "game/OwnEffects.h"

#include <algorithm>
#include <cmath>

#include "game/CActorModelBase.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

OwnEffects::~OwnEffects(void) { RemoveAll(); }

CMatrix OwnEffects::GetPlace(const CActorModelBase& Whose, int32_t Part) noexcept
{
    switch (Part)
    {
    case kAtFeet:
        return Whose.GetMatrix();

    case kAtWaist:
        return Whose.GetWaistMatrix();

    default:
        return Whose.GetPartPlace(Part);
    }
}

void OwnEffects::Add(const CActorModelBase& Whose, uint32_t Number, int32_t Part, const CVector& Color, float Size)
{
    static constexpr float kGamma = 2.2f; // 0x140D4F09C

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const auto IsIt = [&](const Entry& Known) { return Known.m_Number == Number && Known.m_Part == Part && Effects.IsPlaying(Known.m_Effect); };

    if (std::any_of(m_Entries.begin(), m_Entries.end(), IsIt))
    {
        return;
    }

    const tp::effect_lib::CEffectHandle Made = Effects.CreateByNumber(Number, GetPlace(Whose, Part));
    tp::effect_lib::CEffect* const pEffect = Effects.Find(Made);

    if (pEffect == nullptr)
    {
        return;
    }

    pEffect->SetColor({ std::pow(Color.m_X, kGamma), std::pow(Color.m_Y, kGamma), std::pow(Color.m_Z, kGamma), 1.0f });
    pEffect->SetScale({ Size, Size, Size, Size });
    m_Entries.push_back({ Number, Part, Made });
}

void OwnEffects::Remove(uint32_t Number, int32_t Part) noexcept
{
    const auto IsMeant = [Number, Part](const Entry& Known)
    { return Known.m_Number == Number && (Part == kAnywhere || Known.m_Part == Part); };

    for (const Entry& Known : m_Entries)
    {
        if (IsMeant(Known))
        {
            SnowEffectMan::GetInstance().Stop(Known.m_Effect, false);
        }
    }

    std::erase_if(m_Entries, IsMeant);
}

void OwnEffects::RemoveAll(void) noexcept
{
    for (const Entry& Known : m_Entries)
    {
        SnowEffectMan::GetInstance().Stop(Known.m_Effect, false);
    }

    m_Entries.clear();
}

void OwnEffects::Update(const CActorModelBase& Whose) noexcept
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    std::erase_if(m_Entries, [&Effects](const Entry& Known) { return !Effects.IsPlaying(Known.m_Effect); });

    for (const Entry& Known : m_Entries)
    {
        Effects.Find(Known.m_Effect)->SetTransform(GetPlace(Whose, Known.m_Part));
    }
}
