#include "game/CActorDamageDummy.h"

#include "game/DamageInfo.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"

CActorDamageDummy::CActorDamageDummy(void) { SetKind(Kind_Enemy); }

void CActorDamageDummy::SetUp(float Radius, std::string_view Function)
{
    m_HitRadius = Radius;
    m_Function = Function;
}

bool CActorDamageDummy::TakeHit(DamageInfo& Hit, DamageResult& /*Result*/, int32_t /*Ball*/)
{
    if (!m_Function.empty())
    {
        ScriptValues Arguments;
        Arguments.Add(ScriptActors::GetInstance().GetId(*this));
        Arguments.Add(Hit.m_Life);
        Arguments.Add(Hit.Has(DamageFlag_Magic_maybe) ? 1 : 0);
        ScriptCallbacks::GetInstance().Request(m_Function.c_str(), &Arguments);
    }

    return true;
}
