#include "game/ActorMan.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/ActionMarkers.h"
#include "game/ActorPlayable.h"
#include "game/ActorBlackHand.h"
#include "game/CActorAnimal.h"
#include "game/CActorBox.h"
#include "game/CActorCasketBox.h"
#include "game/CActorDoor.h"
#include "game/CActorEagle.h"
#include "game/CActorDamageDummy.h"
#include "game/CActorGiant.h"
#include "game/CActorGretel.h"
#include "game/CActorHansel.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorMachomanLeader.h"
#include "game/CActorModelBase.h"
#include "game/CActorPartner.h"
#include "game/CActorPriest.h"
#include "game/CActorSmallman.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"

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
    {
        auto Thing = std::make_unique<CActorModelBase>(kEventChannels);
        Thing->SetKind(CActor::Kind_Event);

        return Thing;
    }

    case ActorMan::ClassNumber::Kaine:
        return std::make_unique<CActorKaine>();

    case ActorMan::ClassNumber::Eagle:
        return std::make_unique<CActorEagle>();

    case ActorMan::ClassNumber::Animal:
        return std::make_unique<CActorAnimal>();

    case ActorMan::ClassNumber::AnimalHasTwoSequencer:
        return std::make_unique<CActorAnimalHasTwoSequencer>();

    case ActorMan::ClassNumber::Door:
        return std::make_unique<CActorDoor>();

    case ActorMan::ClassNumber::HumanNpc:
        return std::make_unique<CActorHumanNpc>();

    case ActorMan::ClassNumber::MachomanLeader:
        return std::make_unique<CActorMachomanLeader>();

    case ActorMan::ClassNumber::GiantCycrops:
        return std::make_unique<CActorGiantCycrops>();

    case ActorMan::ClassNumber::Hansel:
    case ActorMan::ClassNumber::HanselOther:
        return std::make_unique<CActorHansel>();

    case ActorMan::ClassNumber::Gretel:
        return std::make_unique<CActorGretel>();

    case ActorMan::ClassNumber::SmallmanSword:
    case ActorMan::ClassNumber::SmallmanSwordOther:
        return std::make_unique<CActorSmallmanSword>();

    case ActorMan::ClassNumber::SmallmanGrapple:
        return std::make_unique<CActorSmallmanGrapple>();

    case ActorMan::ClassNumber::SmallmanArcher:
        return std::make_unique<CActorSmallmanArcher>();

    case ActorMan::ClassNumber::SmallmanMagic:
        return std::make_unique<CActorSmallmanMagic>();

    case ActorMan::ClassNumber::Box:
    case ActorMan::ClassNumber::BoxOfDesert:
        return std::make_unique<CActorBox>();

    case ActorMan::ClassNumber::CrateOfRobots:
    case ActorMan::ClassNumber::CrateOfCastle:
    case ActorMan::ClassNumber::CrateTall:
    case ActorMan::ClassNumber::CrateSmall:
        return std::make_unique<CActorCasketBox>(Number);

    case ActorMan::ClassNumber::DamageDummy:
        return std::make_unique<CActorDamageDummy>();

    case ActorMan::ClassNumber::CADummy:
        return std::make_unique<CActorCADummy>();

    case ActorMan::ClassNumber::BlackHand:
        return std::make_unique<snow::ActorBlackHand>();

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

    m_Movement.Forget(Actor);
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
    m_Movement.Clear();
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
    const bool AreHeld = (CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Actors) != 0;

    if (AreHeld && !snow::PlayableManager::GetInstance().IgnoresPause())
    {
        return;
    }

    // An actor may make others, which wait for the next frame, and may remove others, too.
    std::vector<CActor::Handle> Present;
    std::transform(m_Actors.begin(), m_Actors.end(), std::back_inserter(Present), [](const auto& Actor) { return Actor->GetHandle(); });

    for (const CActor::Handle& Which : Present)
    {
        CActor* const pActor = CActor::Find(Which);

        const bool Decides = pActor != nullptr && TakesPart(*pActor) && !pActor->IsMovedByScene() &&
                             (!AreHeld || (pActor->GetKind() & CActor::Kind_Player) != 0);

        if (Decides && !pActor->Execute(Seconds * pActor->GetSpeed()))
        {
            Remove(*pActor);
        }
    }
}

void ActorMan::Update(float Seconds)
{
    const bool StandStill = (CScriptMan::GetInstance().GetPause() & (CScriptMan::Pause_Actors | CScriptMan::Pause_Fight)) != 0;

    static constexpr uint32_t kMovesAlone = CActor::Kind_Player | CActor::Kind_Level | CActor::Kind_Event;

    std::vector<CActor*> Together;

    for (const std::unique_ptr<CActor>& Actor : m_Actors)
    {
        if (!TakesPart(*Actor))
        {
            continue;
        }

        // Who acts in a scene of the story is left out of every pause (0x1400E3880 with 1023, read).
        if (auto* const pModel = Actor->IsMovedByScene() ? dynamic_cast<CActorModelBase*>(Actor.get()) : nullptr)
        {
            pModel->UpdateInScene(Seconds);
            continue;
        }

        const bool IsFree = (Actor->GetKind() & CActor::Kind_Player) != 0 && snow::PlayableManager::GetInstance().IgnoresPause();

        if (StandStill && !IsFree)
        {
            continue;
        }

        if ((Actor->GetKind() & kMovesAlone) == 0)
        {
            Together.push_back(Actor.get());
            continue;
        }

        const float Own = Seconds * Actor->GetSpeed();
        Actor->UpdateModel(Own);
        Actor->CollideWithLevel(Seconds, m_Frame);
        Actor->ApplyWay();
        Actor->LastUpdate(Own);
    }

    if (StandStill)
    {
        return;
    }

    const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    m_Movement.Begin(std::move(Together), pPlayer != nullptr ? pPlayer->GetPosition() : tp::K_MATH::CVector{});

    for (size_t Index = 0; Index < m_Movement.GetActors().size(); ++Index)
    {
        // Another one may have had it removed.
        if (CActor* const pActor = m_Movement.GetActors()[Index]; pActor != nullptr)
        {
            const float Own = Seconds * pActor->GetSpeed();
            pActor->UpdateModel(Own);
            m_Movement.Move(Index, Seconds, m_Frame);
            pActor->LastUpdate(Own);
        }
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
