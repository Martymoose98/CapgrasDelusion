#include "game/CActorCasketBox.h"

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/DropItems.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CVector;

CActorCasketBox::CActorCasketBox(ActorMan::ClassNumber Class) : m_Class(Class)
{
    static constexpr float kLargeEdge = 1.0f;
    static constexpr float kSmallEdge = 0.5f;
    static constexpr float kMiddleOfTall = 2.0f;
    static constexpr float kWeight = 1000.0f;

    const bool IsSmall = Class == ActorMan::ClassNumber::CrateSmall;
    m_HalfEdge = IsSmall ? kSmallEdge : kLargeEdge;
    m_WaistOffset = { 0.0f, Class == ActorMan::ClassNumber::CrateTall ? kMiddleOfTall : m_HalfEdge, 0.0f };

    // The collision of its model is in the way, and no ball round it.
    m_Radius = 0.0f;
    m_HitRadius = 0.0f;
    m_Weight = kWeight;

    SetKind(Kind_Enemy); // 329: 0x14019D0D0 (read)
}

std::optional<CVector> CActorCasketBox::GetHitBox(void) const noexcept
{
    static constexpr float kTall = 2.0f;

    const float Height = m_Class == ActorMan::ClassNumber::CrateTall ? kTall : m_HalfEdge;

    return CVector{ m_HalfEdge, Height, m_HalfEdge };
}

bool CActorCasketBox::ExecuteFourth(float Seconds) { return CActorVehicle::ExecuteFourth(Seconds) && !m_bIsBroken; }

bool CActorCasketBox::TakeHit(DamageInfo& /*Hit*/, DamageResult& /*Result*/, int32_t /*Ball*/)
{
    if (!IsAlive())
    {
        return false;
    }

    Break();
    Kill();

    return true;
}

void CActorCasketBox::Break(void)
{
    static constexpr uint32_t kSound = 57; // 0x1401A0F50 (read)

    if (m_bIsBroken)
    {
        return;
    }

    m_bIsBroken = true;
    ShowSplinters(!DropItems::GetInstance().Leave(*this, GetHabits().m_DropRow, false));

    const CVector Place = GetPosition();
    capgras::Log("a crate breaks at (%.2f %.2f %.2f)", Place.m_X, Place.m_Y, Place.m_Z);
    CAudioMan::GetInstance().PlaySe(kSound, &Place);
}

void CActorCasketBox::ShowSplinters(bool WasEmpty) const
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    switch (m_Class)
    {
    case ActorMan::ClassNumber::CrateOfRobots:
        Effects.CreateByNumber(WasEmpty ? 8083 : 8249, GetMatrix());
        break;

    case ActorMan::ClassNumber::CrateTall:
        Effects.Create(WasEmpty ? "efC_breakBox05" : "efC_breakBox06", GetMatrix());
        break;

    case ActorMan::ClassNumber::CrateSmall:
        Effects.CreateByNumber(WasEmpty ? 514 : 515, GetMatrix());
        break;

    default:
        break; // the one of the castle has none
    }
}
