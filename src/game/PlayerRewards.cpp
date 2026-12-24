#include "game/ActorPlayable.h"

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/CPlayerParam.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/LevelUpNotice.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"

/** @brief What the player gets from those whom they have beaten. */

namespace snow
{

void ActorPlayable::TakeReward(const CActor& Beaten, bool ByFinisher)
{
    static constexpr int32_t kMessage = 212; // to the script of the map
    static constexpr float kMagicByFinisher = 2.5f; // 0x140AD78B4

    auto* const pNumbers = dynamic_cast<CPlayerParam*>(GetParameters());

    if (pNumbers == nullptr)
    {
        return;
    }

    if (ByFinisher)
    {
        capgras::NotBuilt(0x14035C420, "the blur in the picture when a finishing blow kills");
    }

    // Retail multiplies both by how many blows have met without a pause (0x1406B40F0, +0x64010 of the player) and by what works on the
    // player for a while. Neither is built, so nothing is added here either.
    CPlayerParam::Get(0).AddExperience(Beaten.GetExperience(), false); // the same but for one who is played instead: PartnerSwitch

    if (const float Magic = static_cast<float>(Beaten.GetMagicOfDeath()) * (ByFinisher ? kMagicByFinisher : 1.0f); Magic > 0.0f)
    {
        // Ours: in retail it flies to the player in some balls.
        capgras::NotBuilt(0x140353A90, "the balls that carry magic from the dead to the player, who has it at once instead");
        pNumbers->SetMagic(pNumbers->GetMagic() + Magic);
    }

    capgras::Log("beaten: experience %d, magic %d, now %.0f of %.0f", Beaten.GetExperience(), Beaten.GetMagicOfDeath(),
                 pNumbers->GetMagic(), pNumbers->GetMaxMagic());

    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    Callbacks.AnnounceMessage(kMessage);
    Callbacks.AnnounceKill(Beaten.GetClassNumber());
}

/** @brief Whoever stands near is thrown back, and bullets are gone; nobody loses life. As 0x140672720 asks 0x140371970 for it (read). */
static DamageInfo MakeLevelUpWave(const ActorPlayable& Player)
{
    static constexpr float kRadius = 3.0f;
    static constexpr float kThrowForce = 1.5f;

    DamageInfo Wave;
    Wave.m_Attacker = Player.GetHandle();
    Wave.m_Kind = 3;
    Wave.m_Reach = DamageInfo::Reach::Near;
    Wave.m_Blow = DamageMan::GetInstance().MakeBlow(Wave.m_Kind);
    Wave.m_Endurance = 1;
    Wave.m_Guard = 1;
    Wave.m_ThrowForce = kThrowForce;
    Wave.m_Bonus = 1.0f;
    Wave.m_Point = Player.GetPosition();
    Wave.m_Direction = Player.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Wave.m_Flags = DamageFlag_Magic_maybe | DamageFlag_SparesGuard | DamageFlag_Heavy | DamageFlag_NoDefence | DamageFlag_Throws |
                   DamageFlag_HitsBullet | DamageFlag_HitsBullets;
    Wave.m_Teams = Player.GetTargets();
    Wave.m_Size = kRadius;

    return Wave;
}

void ActorPlayable::ShowLevelUp(std::optional<int32_t> Level)
{
    static constexpr uint32_t kSound = 24;
    static constexpr float kVolume = 3.0f;
    static constexpr const char* kEffect = "efP_levelUp";

    CAudioMan::GetInstance().PlaySe(kSound, nullptr, kVolume);
    SnowEffectMan::GetInstance().Create(kEffect, GetMatrix());
    DamageMan::GetInstance().Add(MakeLevelUpWave(*this));
    LevelUpNotice::GetInstance().Show(Level.value_or(CPlayerParam::Get(0).GetLevel()));
}

} // namespace snow
