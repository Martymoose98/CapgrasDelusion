#include "game/PeopleTalks.h"

#include <memory>

#include "game/ActorMan.h"
#include "game/CTalkWindow.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"
#include "game/RadioWindow.h"
#include "game/ScriptCallbacks.h"

/** @brief The two talks of a person: the scripts call them 0 and 1. */
static constexpr int32_t kByButton = 0;
static constexpr int32_t kInPassing = 1;

PeopleTalks& PeopleTalks::GetInstance(void)
{
    static PeopleTalks s_Instance;

    return s_Instance;
}

void PeopleTalks::Update(void)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        auto* const pPerson = dynamic_cast<CActorHumanNpc*>(Actor.get());

        if (pPerson == nullptr)
        {
            continue;
        }

        if (pPerson->TakeSpokenTo() && !pPerson->IsBusy() && !CTalkWindow::GetInstance().IsOpen())
        {
            Speak(*pPerson, *pPlayer);
        }

        if (HasAnything(*pPerson, kInPassing) && !pPerson->IsBusy())
        {
            SayInPassing(*pPerson, *pPlayer);
        }
    }
}

bool PeopleTalks::HasAnything(const CActorHumanNpc& Person, int32_t Slot) noexcept
{
    return Person.GetTalk(Slot) >= 0 || !Person.GetTalkCallback(Slot).m_Function.empty();
}

/** @brief If the script wants to do it itself, that comes first. 0x1402FE840 (read). */
bool PeopleTalks::CallScript(CActorHumanNpc& Person, int32_t Slot)
{
    const CActorHumanNpc::TalkCallback& Wanted = Person.GetTalkCallback(Slot);

    if (Wanted.m_Function.empty())
    {
        return false;
    }

    Person.SetBusy(ScriptCallbacks::GetInstance().Request(Wanted.m_Function.c_str(), &Wanted.m_Arguments));

    return true;
}

void PeopleTalks::Speak(CActorHumanNpc& Person, const snow::ActorPlayable& Player)
{
    if (!CallScript(Person, kByButton) && Person.GetTalk(kByButton) >= 0)
    {
        Person.SpeakTo(Player, Person.GetTalk(kByButton));
    }
}

/**
 * @brief The second talk is a number of the radio. When they notice the player, they say it with a chance of one in five, and then never
 * again; else the player has to go out of their view and come back. 0x1402FE7A0 (read).
 */
void PeopleTalks::SayInPassing(CActorHumanNpc& Person, const snow::ActorPlayable& Player)
{
    static constexpr float kChancePercent = 20.0f;

    if (!Person.LookFor(Player) || CallScript(Person, kInPassing))
    {
        return;
    }

    if (GameRandom::GetFloat(0.0f, 100.0f) <= kChancePercent)
    {
        RadioWindow::GetInstance().Set(Person.GetTalk(kInPassing));
        Person.SetTalk(kInPassing, CActorHumanNpc::kNoTalk);
    }
}
