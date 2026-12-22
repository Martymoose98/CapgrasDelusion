#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "libtp/fnd/SafeHandle.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fnd/Text.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/res/ResourcePack.h"

namespace tp::fwk
{

class Actor;
class ActorManager;

/** @brief What an actor is made from. The name is retail's (RTTI), the fields are read in the constructor 0x14003F1E0. */
struct ActorSeed
{
    fnd::Text<32> m_Name; // +0x00
    uint64_t m_Id = 0;    // +0x28, printed as two groups of eight digits
    uint8_t m_Group = 0;  // +0x30, an index into the manager's groups
};

/** @brief The frame as one actor sees it: with its own speed of time. Read in 0x140050060. */
struct ActorFrame : FrameInfo
{
    float m_ActorDeltaSeconds = 0.0f; // the frame's time multiplied by the actor's scale
};

/**
 * @brief What an actor and each of its components are asked to do. The seven phases have the names of retail's markers, in the order of the
 * vtable (0x140D4D7D8 and 0x140D4DA10); the other names are ours.
 */
class ActorPhases
{
public:
    virtual ~ActorPhases(void) = default;

    /** @brief Slot 4, before the state changes; slot 5, after it changed to active or inactive. */
    virtual void OnStateChanging(void) {}
    virtual void OnActiveChanged(bool) {}

    /** @brief Slots 6 to 12. */
    virtual void OnPreUpdate(const ActorFrame&) {}
    virtual void OnUpdate(const ActorFrame&) {}
    virtual void OnPreUpdatePosition(const ActorFrame&) {}
    virtual void OnUpdatePosition(const ActorFrame&) {}
    virtual void OnPostUpdatePosition(const ActorFrame&) {}
    virtual void OnPostAnimation(const ActorFrame&) {}
    virtual void OnDrawUpdate(const ActorFrame&) {}
};

/** @brief A part of an actor: its mesh, its commands. Class name from RTTI (vtable 0x140D4DA10). */
class ActorComponent : public ActorPhases
{
public:
    /** @brief Slot 3, every frame of the actor's creation until it is true for all components at once. */
    virtual bool IsCreated(void) { return true; }

    /** @brief Slot 2, after each IsCreated that was false. */
    virtual void Create(void) {}
};

/**
 * @brief An entity of libtp's own framework. Class name, bases and the 13 virtual functions are retail's (RTTI, vtable 0x140D4D7D8). The
 * game uses it for one class, AreaActor; everything else in it is one of Cavia's CActor. By itself an actor only hands every call on to its
 * components.
 */
class Actor : public ActorPhases
{
public:
    static constexpr uint32_t kCapacity = 5120;
    using Handle = fnd::SafeHandle<Actor, kCapacity>;

    /** @brief +0x198 and +0x199. The names of 3 to 5 are those of retail's debug texts. */
    enum class State : uint8_t
    {
        WaitingForParent = 1, // created itself, but not the actor it hangs on
        Created = 2,
        Active = 3,
        Inactive = 4,  // "inactv"
        Destroyed = 5, // "destry"
        None = 6,      // a new actor's state, and no request
    };

    explicit Actor(const ActorSeed& Seed);

    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    /** @brief Slot 2, once, at the start of the creation; slot 3, once, when the actor's PACK is there. */
    virtual void OnCreateStart(void) {}
    virtual void OnCreate(void) {}

    void OnStateChanging(void) override;
    void OnActiveChanged(bool IsActive) override;
    void OnPreUpdate(const ActorFrame& Frame) override;
    void OnUpdate(const ActorFrame& Frame) override;
    void OnPreUpdatePosition(const ActorFrame& Frame) override;
    void OnUpdatePosition(const ActorFrame& Frame) override;
    void OnPostUpdatePosition(const ActorFrame& Frame) override;
    void OnPostAnimation(const ActorFrame& Frame) override;
    void OnDrawUpdate(const ActorFrame& Frame) override;

    void AddComponent(std::unique_ptr<ActorComponent> Component) { m_Components.push_back(std::move(Component)); }

    /** @brief The actor waits for this PACK before OnCreate. */
    void SetPack(fnd::SharedHandle<res::ResourcePack> Pack) noexcept { m_Pack = std::move(Pack); }

    /** @brief The actor this one hangs on: it becomes active only while the other is. */
    void SetParent(Actor* Parent) noexcept { m_Parent = Parent != nullptr ? Parent->GetHandle() : Handle(); }

    void SetTimeScale(float Scale) noexcept { m_TimeScale = Scale; }

    Handle GetHandle(void) const noexcept { return m_Node.GetHandle(); }
    const char* GetName(void) const noexcept { return m_Name.Get(); }
    uint64_t GetId(void) const noexcept { return m_Id; }
    State GetState(void) const noexcept { return m_State; }

private:
    friend class ActorManager;

    bool AdvanceCreation(void);
    bool IsParentCreated(void) const noexcept;
    bool IsParentActive(void) const noexcept;

    Handle::Node m_Node;             // +0xB8
    fnd::Text<32> m_Name;            // +0x130
    uint64_t m_Id;                   // +0x158
    uint8_t m_Group;                 // +0x160
    std::vector<std::unique_ptr<ActorComponent>> m_Components; // +0x168
    State m_State = State::None;     // +0x198
    State m_Request = State::None;   // +0x199
    bool m_bCreateCalled = false;    // the part of +0x19C that remembers whether OnCreate was called
    bool m_bCreating = false;        // bit 0 of +0xB0: not there yet, or not there any more
    bool m_bInactive = false;        // bit 1
    float m_TimeScale = 1.0f;        // +0x1AC
    fnd::SharedHandle<res::ResourcePack> m_Pack; // +0x1B0

    // Retail's is a pointer in ActorLocator (+0x30) that the other actor's end clears; a handle does the same.
    Handle m_Parent;
};

} // namespace tp::fwk
