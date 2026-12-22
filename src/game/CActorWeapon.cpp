#include "game/CActorWeapon.h"

void CActorWeapon::UpdateModel(float Seconds)
{
    if (!GetMotion().IsNew())
    {
        PrepareExecute(0.0f);
    }

    CActorModelBase::UpdateModel(Seconds);
}

void CActorWeapon::OnModelSet(void) noexcept
{
    if (tp::mot::CMotionManagerBase* const pManager = GetMotion().GetManager())
    {
        pManager->GetPhysicsBones().SetHasFloor(false);
    }
}
