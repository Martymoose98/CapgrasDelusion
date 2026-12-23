#include "game/ActorPlayable.h"

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/CPlayerParam.h"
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

    // Retail multiplies both by how many blows have met without a pause (0x1406B40F0, +0x64010 of the player) and by what works on the player
    // for a while. Neither is built, so nothing is added here either.
    pNumbers->AddExperience(Beaten.GetExperience(), false);

    if (const float Magic = static_cast<float>(Beaten.GetMagicOfDeath()) * (ByFinisher ? kMagicByFinisher : 1.0f); Magic > 0.0f)
    {
        // Ours: in retail it flies to the player in some balls.
        capgras::NotBuilt(0x140353A90, "the balls that carry magic from the dead to the player, who has it at once instead");
        pNumbers->SetMagic(pNumbers->GetMagic() + Magic);
    }

    capgras::Log("beaten: experience %d, magic %d, now %.0f of %.0f", Beaten.GetExperience(), Beaten.GetMagicOfDeath(), pNumbers->GetMagic(),
                 pNumbers->GetMaxMagic());

    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    Callbacks.AnnounceMessage(kMessage);
    Callbacks.AnnounceKill(Beaten.GetClassNumber());
}

void ActorPlayable::ShowLevelUp(std::optional<int32_t> /*Level*/)
{
    static constexpr uint32_t kSound = 24;
    static constexpr float kVolume = 3.0f;
    static constexpr const char* kEffect = "efP_levelUp";

    CAudioMan::GetInstance().PlaySe(kSound, nullptr, kVolume);
    SnowEffectMan::GetInstance().Create(kEffect, GetMatrix());
    capgras::NotBuilt(0x140371970, "the wave of a new level, which throws enemies back");
    capgras::NotBuilt(0x1400CD160, "the picture that says which level the player has reached");
}

} // namespace snow
