#include "game/ActionSounds.h"

#include <algorithm>

#include "game/ActionCommands.h"
#include "game/ActorActionBody.h"
#include "game/ActorWhiteBook.h"
#include "game/CollisionWorld.h"
#include "game/GroundMaterials.h"
#include "game/PlayableManager.h"
#include "game/SoundGameObject.h"
#include "game/TaskSound.h"

namespace snow
{

using command::EffectLife;
using command::SoundSource;
using tp::fwk::ActionCommand;
using tp::fwk::ActionCommandExecutorBase;

// ---- What has begun --------------------------------------------------------------------------------------------------------------------

void SoundWork::Add(int32_t Tag, SoundHandle Sound)
{
    const CAudioMan& Sounds = CAudioMan::GetInstance();
    std::erase_if(m_Entries, [&Sounds](const Entry& Next) { return !Sounds.IsPlaying(Next.m_Sound); });

    if (Sound)
    {
        m_Entries.push_back({ Tag, Sound });
    }
}

void SoundWork::Stop(int32_t Tag) noexcept
{
    if (Tag < 0)
    {
        StopAll();

        return;
    }

    const auto IsOther = [Tag](const Entry& Each) { return Each.m_Tag != Tag; };
    const auto First = std::stable_partition(m_Entries.begin(), m_Entries.end(), IsOther);

    for (auto Next = First; Next != m_Entries.end(); ++Next)
    {
        CAudioMan::GetInstance().Stop(Next->m_Sound, 0.0f);
    }

    m_Entries.erase(First, m_Entries.end());
}

void SoundWork::StopAll(void) noexcept
{
    // Retail asks for -1 seconds here; what the engine makes of that was not read. Ours ends them at once.
    for (const Entry& Next : m_Entries)
    {
        CAudioMan::GetInstance().Stop(Next.m_Sound, 0.0f);
    }

    m_Entries.clear();
}

SoundHandle ActorSoundSources::Play(const ActorActionModel& Actor, SoundSource Source, const char* Name)
{
    if (Name == nullptr || *Name == '\0' || !TaskSound::GetInstance().IsRunning())
    {
        return {};
    }

    const size_t Index = std::min(static_cast<size_t>(Source), kSourceCount - 1);

    if (!m_Objects[Index])
    {
        m_Objects[Index] = std::make_unique<tp::sound::GameObject>("ActionSoundObject");
        m_Switches.GiveTo(*m_Objects[Index]);
        m_Objects[Index]->SetPosition(Actor.GetSoundPlace(static_cast<SoundSource>(Index)));
    }

    return CAudioMan::GetInstance().PlaySe(Name, *m_Objects[Index]);
}

void ActorSoundSources::SetSwitch(const char* Group, const char* Value)
{
    m_Switches.Set(Group, Value);

    for (const auto& Object : m_Objects)
    {
        if (Object)
        {
            Object->SetSwitch(Group, Value);
        }
    }
}

void ActorSoundSources::Update(const ActorActionModel& Actor)
{
    for (size_t Index = 0; Index < m_Objects.size(); ++Index)
    {
        if (m_Objects[Index])
        {
            m_Objects[Index]->SetPosition(Actor.GetSoundPlace(static_cast<SoundSource>(Index)));
        }
    }
}

// ---- The commands -----------------------------------------------------------------------------------------------------------------------

static ActorActionBody& GetActor(const ActionCommandExecutorBase& Executor) noexcept
{
    return static_cast<const ActionCommandExecutor&>(Executor).GetActor();
}

/** @brief Starts it, and lets the action or the state end it. */
static void Start(ActorActionBody& Actor, EffectLife Life, int32_t Tag, SoundSource Source, const char* Name)
{
    const SoundHandle Sound = Actor.GetSoundSources().Play(Actor, Source, Name);

    if (Sound && Life != EffectLife::Own)
    {
        Actor.GetSoundWork(Life == EffectLife::State).Add(Tag, Sound);
    }
}

static void StartSound(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::Sound& Wanted = Command.As<command::Sound>();

    if (Wanted.m_Life <= EffectLife::Own)
    {
        Start(GetActor(Executor), Wanted.m_Life, Wanted.m_Tag, Wanted.m_Source, Wanted.m_Name.Get());
    }
}

/** @brief The sound for the ground at the command's place or under the actor, or null. 0x140668D20 (read). */
static const char* FindName(ActorActionBody& Actor, const command::SoundOfGround& Wanted)
{
    if (Wanted.m_bNotInAir != 0 && Actor.IsInAir())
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

    return GroundMaterials::GetInstance().FindStepSound(Wanted.m_Set.Get(), GroundMaterials::ToMaterial(Material));
}

static void StartSoundOfGround(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::SoundOfGround& Wanted = Command.As<command::SoundOfGround>();
    ActorActionBody& Actor = GetActor(Executor);

    if (Wanted.m_Life <= EffectLife::Own)
    {
        Start(Actor, Wanted.m_Life, Wanted.m_Tag, Wanted.m_Source, FindName(Actor, Wanted));
    }
}

static void StartSoundOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::SoundOfBook& Wanted = Command.As<command::SoundOfBook>();
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();
    const bool IsLed = pBook != nullptr && pBook->GetMode() == ActorWhiteBook::Mode::Acts;
    const char* const pName = Wanted.m_Name.Get();

    if (pBook == nullptr || (!IsLed && Wanted.m_bAlways == 0) || Wanted.m_Life >= EffectLife::Own || pName == nullptr || *pName == '\0')
    {
        return;
    }

    if (const SoundHandle Sound = pBook->PlaySe(pName))
    {
        GetActor(Executor).GetSoundWork(Wanted.m_Life == EffectLife::State).Add(Wanted.m_Tag, Sound);
    }
}

static void StopSound(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const command::EndSound& Ended = Command.As<command::EndSound>();

    for (const bool OfState : { true, false })
    {
        GetActor(Executor).GetSoundWork(OfState).Stop(Ended.m_Tag);
    }
}

void AddSoundCommands(std::span<ActionCommandExecutorBase::Handler> Handlers) noexcept
{
    Handlers[command::Sound::kType] = &StartSound;
    Handlers[command::SoundOfGround::kType] = &StartSoundOfGround;
    Handlers[command::SoundOfBook::kType] = &StartSoundOfBook;
    Handlers[command::EndSound::kType] = &StopSound;
}

} // namespace snow
