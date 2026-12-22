#include "game/PeopleTalks.h"

#include <cmath>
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
            Speak(*pPerson);
        }

        if (HasAnything(*pPerson, kInPassing) && !pPerson->IsBusy())
        {
            SayInPassing(*pPerson, pPlayer->GetPosition());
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

void PeopleTalks::Speak(CActorHumanNpc& Person)
{
    if (!CallScript(Person, kByButton) && Person.GetTalk(kByButton) >= 0)
    {
        CTalkWindow::GetInstance().Start(Person.GetTalk(kByButton));
    }
}

/**
 * @brief The second talk is a number of the radio. When the player comes into their view, they say it with a chance of one in five, and
 * then never again; else the player has to go away and come back. 0x140195131 and 0x1402FE7A0 (read). How far they see is set for each of
 * them in a place that was not found, so the distance and the angle are ours, and walls do not count yet.
 */
void PeopleTalks::SayInPassing(CActorHumanNpc& Person, const tp::K_MATH::CVector& Player)
{
    static constexpr float kViewDistance = 7.5f;
    static constexpr float kLeastFacing = 0.5f; // the cosine of 60 degrees to either side
    static constexpr float kChancePercent = 20.0f;

    const tp::K_MATH::CVector Way = Player - Person.GetPosition();
    const tp::K_MATH::CVector Ahead = Person.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const float Distance = std::hypot(Way.m_X, Way.m_Y, Way.m_Z);
    const bool IsNear = Distance < kViewDistance;
    const bool IsSeen = IsNear && Way.m_X * Ahead.m_X + Way.m_Z * Ahead.m_Z >= kLeastFacing * Distance;
    bool& WasSeen = m_Seen[&Person];

    if (IsSeen && !WasSeen && CallScript(Person, kInPassing))
    {
        WasSeen = true;
        return;
    }

    if (IsSeen && !WasSeen && GameRandom::GetFloat(0.0f, 100.0f) <= kChancePercent)
    {
        RadioWindow::GetInstance().Set(Person.GetTalk(kInPassing));
        Person.SetTalk(kInPassing, CActorHumanNpc::kNoTalk);
    }

    WasSeen = IsNear && (WasSeen || IsSeen);
}
