#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "libtp/fwk/Actor.h"

namespace tp::fwk
{

/**
 * @brief Every actor of libtp's framework, by group and state. Class name and singleton are retail's (RTTI, vtable 0x140D4E250). Its
 * intrusive lists are vectors here; the orders are the same.
 */
class ActorManager
{
public:
    using ActorFactory = std::unique_ptr<Actor> (*)(const ActorSeed&);

    /** @brief 0x14007C360 (read). */
    static ActorManager& GetInstance(void);

    ActorManager(void) = default;
    ~ActorManager(void) { Finalize(); }

    ActorManager(const ActorManager&) = delete;
    ActorManager& operator=(const ActorManager&) = delete;

    /** @brief Makes the groups. 0x14004F200 and 0x14004F3D0 (read). */
    void Initialize(std::span<const char* const> GroupNames);

    /** @brief Deletes every actor. 0x14004F340 (read). */
    void Finalize(void);

    /**
     * @brief Says how to make the actors of a class. Retail's ClassInfo objects enter themselves by the hash of the class's name before the
     * program starts (0x140001BE0 for AreaActor, read).
     */
    void RegisterClass(const char* Name, ActorFactory Factory);

    /**
     * @brief Makes an actor of a class; it starts with the next CreateUpdate. Ours: retail has the parts (0x14006A140, the lists), but
     * nothing in the executable was found that uses them.
     * @return an empty handle for a class nobody registered or a group that does not exist.
     */
    Actor::Handle Create(const char* ClassName, const ActorSeed& Seed, bool StartsActive = true);

    /** @brief Takes over an actor that exists already. */
    Actor::Handle Add(std::unique_ptr<Actor> NewActor, bool StartsActive = true);

    /** @brief Asks for a change that the next CreateUpdate makes; one that is not made yet is replaced. */
    void RequestActive(Actor& Target, bool IsActive) { SetRequest(Target, IsActive ? Actor::State::Active : Actor::State::Inactive); }
    void RequestDestroy(Actor& Target) { SetRequest(Target, Actor::State::Destroyed); }

    /** @brief "Actor::CreateUpdate", 0x14004F440 (read): moves creations on, then makes the changes that were asked for. */
    void CreateUpdate(void);

    /** @brief "Actor::DestroyUpdate", 0x14004FDC0 (read): deletes the destroyed actors, at the end of the frame. */
    void DestroyUpdate(void);

    /** @brief The seven phases over every active actor, group by group. 0x14004FE80, 50060, 50220, 50400, 505E0, 507C0, 509A0 (read). */
    void PreUpdate(const FrameInfo& Frame) { ForEachActive(&Actor::OnPreUpdate, Frame); }
    void Update(const FrameInfo& Frame) { ForEachActive(&Actor::OnUpdate, Frame); }
    void PreUpdatePosition(const FrameInfo& Frame) { ForEachActive(&Actor::OnPreUpdatePosition, Frame); }
    void UpdatePosition(const FrameInfo& Frame) { ForEachActive(&Actor::OnUpdatePosition, Frame); }
    void PostUpdatePosition(const FrameInfo& Frame) { ForEachActive(&Actor::OnPostUpdatePosition, Frame); }
    void PostAnimation(const FrameInfo& Frame) { ForEachActive(&Actor::OnPostAnimation, Frame); }
    void DrawUpdate(const FrameInfo& Frame) { ForEachActive(&Actor::OnDrawUpdate, Frame); }

    /** @brief "Actor::UpdateLocator", 0x140050CB0: works out where everything stands, on the job threads. Not built. */
    void UpdateLocators(void);

    size_t GetActorCount(void) const noexcept { return m_Actors.size(); }

private:
    using ActorList = std::vector<Actor*>;
    using Phase = void (Actor::*)(const ActorFrame&);

    /** @brief 112 bytes in retail. */
    struct Group
    {
        fnd::Text<32> m_Name;
        ActorList m_Active;   // +0x28
        ActorList m_Inactive; // +0x40
        ActorList m_Changing; // +0x58
    };

    void ForEachActive(Phase Function, const FrameInfo& Frame);
    void SetRequest(Actor& Target, Actor::State Request);
    void StartRequests(void);
    void FinishRequests(Group& Changed);
    void Forget(Actor& Target) noexcept;

    std::vector<std::unique_ptr<Actor>> m_Actors; // retail's AutoList<Actor>
    std::map<uint32_t, ActorFactory> m_Factories; // by the hash of the class's name
    std::vector<Group> m_Groups;                  // +0x158
    ActorList m_New;                              // +0x10
    ActorList m_Creating;                         // +0x28
    ActorList m_Requests;                         // +0x40
    ActorList m_Destroyed;                        // +0x58
};

} // namespace tp::fwk
