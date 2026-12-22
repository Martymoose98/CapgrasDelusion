#include "game/ActionEffects.h"

#include <algorithm>

#include "game/ActionCommands.h"
#include "game/ActorActionBody.h"
#include "game/ActorWhiteBook.h"
#include "game/CollisionWorld.h"
#include "game/GroundMaterials.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"

namespace snow
{

using command::EffectLife;
using tp::effect_lib::CEffectHandle;
using tp::fwk::ActionCommand;
using tp::fwk::ActionCommandExecutorBase;

void EffectWork::Add(int32_t Tag, CEffectHandle Effect)
{
    const SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    std::erase_if(m_Entries, [&Effects](const Entry& Next) { return !Effects.IsPlaying(Next.m_Effect); });

    if (Effects.IsPlaying(Effect))
    {
        m_Entries.push_back({ Tag, Effect });
    }
}

void EffectWork::Stop(int32_t Tag) noexcept
{
    if (Tag < 0)
    {
        StopAll();
        return;
    }

    std::erase_if(m_Entries,
                  [Tag](const Entry& Next)
                  {
                      if (Next.m_Tag == Tag)
                      {
                          SnowEffectMan::GetInstance().Stop(Next.m_Effect, false);
                      }

                      return Next.m_Tag == Tag;
                  });
}

void EffectWork::StopAll(void) noexcept
{
    for (const Entry& Next : m_Entries)
    {
        SnowEffectMan::GetInstance().Stop(Next.m_Effect, false);
    }

    m_Entries.clear();
}

static ActorActionBody& GetActor(const ActionCommandExecutorBase& Executor) noexcept
{
    return static_cast<const ActionCommandExecutor&>(Executor).GetActor();
}

/**
 * @brief Who ends it. Retail means to end an effect that goes on for ever and belongs to nobody, but asks before the effect knows that it
 * does: nothing happens, and so here.
 */
static void Keep(ActorActionBody& Actor, EffectLife Life, int32_t Tag, CEffectHandle Effect)
{
    if (Life == EffectLife::Action || Life == EffectLife::State)
    {
        Actor.GetEffectWork(Life == EffectLife::State).Add(Tag, Effect);
    }
}

static void StartEffect(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::Effect& Wanted = Command.As<command::Effect>();
    ActorActionBody& Actor = GetActor(Executor);

    if (Wanted.m_Life <= EffectLife::Own)
    {
        Keep(Actor, Wanted.m_Life, Wanted.m_Tag, Actor.GetEffects().Start(Wanted.m_Look, Wanted.m_Place));
    }
}

/** @brief The look for the ground at the effect's place or under the actor, or null. The part of 0x140668B10 before slot 132. */
static const EffectLook* FindLook(ActorActionBody& Actor, const command::EffectOfGround& Wanted)
{
    const GroundMaterials& Materials = GroundMaterials::GetInstance();

    if ((Wanted.m_bNotInAir != 0 && Actor.IsInAir()) || (Materials.GetSettings().m_bHidesFootEffects && Wanted.m_bNotOfFeet == 0))
    {
        return nullptr;
    }

    const CollisionHit& Own = Actor.GetFloor();
    int32_t Material = Own.m_bHit ? Own.m_Material : 0;

    if (Wanted.m_bLooksForFloor != 0)
    {
        const tp::K_MATH::CVector Point = Actor.GetEffects().FindPlace(Wanted.m_Place).GetColumn(tp::K_MATH::kTranslationColumn);
        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Point, Wanted.m_FloorAbove, Wanted.m_FloorDepth);

        if (!Floor.m_bHit && Wanted.m_bNeedsFloor != 0)
        {
            return nullptr;
        }

        Material = Floor.m_bHit ? Floor.m_Material : Material;
    }

    return Materials.FindEffect(Wanted.m_Set.Get(), GroundMaterials::ToMaterial(Material));
}

static void StartEffectOfGround(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::EffectOfGround& Wanted = Command.As<command::EffectOfGround>();
    ActorActionBody& Actor = GetActor(Executor);

    if (Wanted.m_Life > EffectLife::Own)
    {
        return;
    }

    if (const EffectLook* const pLook = FindLook(Actor, Wanted))
    {
        Keep(Actor, Wanted.m_Life, Wanted.m_Tag, Actor.GetEffects().Start(*pLook, Wanted.m_Place));
    }
}

static void StopEffect(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const int32_t Tag = Command.As<command::StopEffect>().m_Tag;
    ActorActionBody& Actor = GetActor(Executor);
    Actor.GetEffectWork(false).Stop(Tag);
    Actor.GetEffectWork(true).Stop(Tag);
}

static void StartEffectOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::EffectOfBook& Wanted = Command.As<command::EffectOfBook>();
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();
    const bool IsLed = pBook != nullptr && pBook->GetMode() == ActorWhiteBook::Mode::Acts;

    if (pBook != nullptr && (IsLed || Wanted.m_bAlways != 0) && Wanted.m_Life <= EffectLife::Own)
    {
        Keep(GetActor(Executor), Wanted.m_Life, Wanted.m_Tag, pBook->GetEffects().Start(Wanted.m_Look, Wanted.m_Place));
    }
}

void AddEffectCommands(std::span<ActionCommandExecutorBase::Handler> Handlers) noexcept
{
    Handlers[command::Effect::kType] = &StartEffect;
    Handlers[command::EffectOfBook::kType] = &StartEffectOfBook;
    Handlers[command::EffectOfGround::kType] = &StartEffectOfGround;
    Handlers[command::StopEffect::kType] = &StopEffect;
}

} // namespace snow
