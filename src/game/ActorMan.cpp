#include "game/ActorMan.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/CActorDoor.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorMachomanLeader.h"
#include "game/CActorModelBase.h"
#include "game/CActorPriest.h"
#include "game/CActorSmallman.h"
#include "game/CScriptMan.h"

ActorMan& ActorMan::GetInstance(void)
{
    static ActorMan s_Instance;

    return s_Instance;
}

static std::unique_ptr<CActor> CreateByNumber(ActorMan::ClassNumber Number)
{
    static constexpr int32_t kEventChannels = 2; // CActorModel<2, 2, 32>

    switch (Number)
    {
    case ActorMan::ClassNumber::Event:
        return std::make_unique<CActorModelBase>(kEventChannels);

    case ActorMan::ClassNumber::Door:
        return std::make_unique<CActorDoor>();

    case ActorMan::ClassNumber::HumanNpc:
        return std::make_unique<CActorHumanNpc>();

    case ActorMan::ClassNumber::MachomanLeader:
        return std::make_unique<CActorMachomanLeader>();

    case ActorMan::ClassNumber::SmallmanSword:
        return std::make_unique<CActorSmallmanSword>();

    case ActorMan::ClassNumber::SmallmanArcher:
        return std::make_unique<CActorSmallmanArcher>();

    case ActorMan::ClassNumber::SmallmanMagic:
        return std::make_unique<CActorSmallmanMagic>();

    case ActorMan::ClassNumber::Priest:
        return std::make_unique<CActorPriest>();

    default:
        capgras::NotBuilt(0x14018E750, "the other classes of actors");
        return nullptr;
    }
}

CActor* ActorMan::Create(ClassNumber Number, const tp::K_MATH::CMatrix& Place)
{
    std::unique_ptr<CActor> Made = CreateByNumber(Number);

    if (Made == nullptr)
    {
        return nullptr;
    }

    Made->SetClassNumber(static_cast<int32_t>(Number));
    Made->SetNumber(m_NextNumber++);
    Made->SetMatrix(Place);
    m_Actors.push_back(std::move(Made));

    return m_Actors.back().get();
}

void ActorMan::Remove(CActor& Actor, bool Now)
{
    const auto Found = std::find_if(m_Actors.begin(), m_Actors.end(), [&Actor](const auto& Other) { return Other.get() == &Actor; });

    if (Found == m_Actors.end())
    {
        return;
    }

    std::unique_ptr<CActor> Owned = std::move(*Found);
    m_Actors.erase(Found);
    Owned->OnRemove();
    Owned->Die();

    if (!Now)
    {
        m_Removed.push_back(std::move(Owned));
    }
}

void ActorMan::DeleteRemoved(void)
{
    std::erase_if(m_Removed, [](const std::unique_ptr<CActor>& Actor) { return Actor->AgeAfterDeath(); });
}

void ActorMan::DeleteAll(void) noexcept
{
    m_Actors.clear();
    m_Removed.clear();
}

/** @brief Not built: actors that are too far from the camera are left out (0x1400E14F0). */
bool ActorMan::TakesPart(const CActor& Actor) noexcept { return !Actor.IsDead() && Actor.IsActive(); }

void ActorMan::PrepareExecute(float Seconds)
{
    for (const std::unique_ptr<CActor>& Actor : m_Actors)
    {
        if (TakesPart(*Actor) && !Actor->IsMovedByScene())
        {
            Actor->PrepareExecute(Seconds * Actor->GetSpeed());
        }
    }
}

void ActorMan::Execute(float Seconds)
{
    if ((CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Actors) != 0)
    {
        return;
    }

    // An actor may make others, which wait for the next frame, and may remove others, too.
    std::vector<CActor::Handle> Present;
    std::transform(m_Actors.begin(), m_Actors.end(), std::back_inserter(Present), [](const auto& Actor) { return Actor->GetHandle(); });

    for (const CActor::Handle& Which : Present)
    {
        CActor* const pActor = CActor::Find(Which);

        const bool Decides = pActor != nullptr && TakesPart(*pActor) && !pActor->IsMovedByScene();

        if (Decides && !pActor->Execute(Seconds * pActor->GetSpeed()))
        {
            Remove(*pActor);
        }
    }
}

/** @brief Not built: actors push each other out of the way (0x140148C50 and 0x14014B7A0). */
void ActorMan::Update(float Seconds)
{
    if ((CScriptMan::GetInstance().GetPause() & (CScriptMan::Pause_Actors | CScriptMan::Pause_Fight)) != 0)
    {
        return;
    }

    for (const std::unique_ptr<CActor>& Actor : m_Actors)
    {
        if (!TakesPart(*Actor))
        {
            continue;
        }

        const float Own = Seconds * Actor->GetSpeed();
        Actor->UpdateModel(Own);

        if (!Actor->IsMovedByScene())
        {
            Actor->CollideWithLevel(Seconds, m_Frame);
            Actor->ApplyWay();
        }

        Actor->LastUpdate(Own);
    }

    ++m_Frame;
}

void ActorMan::Draw(void)
{
    for (const std::unique_ptr<CActor>& Actor : m_Actors)
    {
        if (TakesPart(*Actor) && Actor->IsShown())
        {
            Actor->Draw();
        }
    }
}
