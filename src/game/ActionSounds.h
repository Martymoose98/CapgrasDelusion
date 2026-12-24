#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "game/ActionEffects.h"
#include "game/CAudioMan.h"
#include "game/SoundGameObject.h"

namespace snow
{

class ActorActionModel;

namespace command
{

/** @brief Where on the actor it is heard. More than these are the waist. 0x1406C6F20 (read) moves the four. */
enum class SoundSource : uint8_t
{
    Actor = 0,
    Weapon = 1,
    Head = 2,
    Waist = 3,
};

/** @brief Starts a sound by its name: 0x14067DD90 (read). The place in it is not used: the source says where. */
struct Sound
{
    static constexpr uint32_t kType = 142;

    uint32_t m_Type;
    int32_t m_Tag;
    EffectLife m_Life;
    SoundSource m_Source;
    uint8_t m_Unused0A[2];
    EffectPlace m_Place;
    tp::fnd::RelPtr<char> m_Name; // +0x64
};

static_assert(offsetof(Sound, m_Name) == 100);

/** @brief Ends those of a number, of the action and of the state: 0x14067F100 (read). It has the fields of the one that starts them. */
struct EndSound
{
    static constexpr uint32_t kType = 148;

    uint32_t m_Type;
    uint8_t m_Unused04[96];
    int32_t m_Tag; // +0x64, below 0: all
};

static_assert(offsetof(EndSound, m_Tag) == 100);

/** @brief The same with the sound that a set has for the ground, as for steps. 0x14067BF30 and 0x140668D20 (read). */
struct SoundOfGround
{
    static constexpr uint32_t kType = 147;

    uint32_t m_Type;
    int32_t m_Tag;
    EffectLife m_Life;
    SoundSource m_Source;
    uint8_t m_Unused0A[2];
    EffectPlace m_Place;
    uint8_t m_bNotInAir;      // +0x64
    uint8_t m_bNeedsFloor;    // +0x65
    uint8_t m_Unused66[2];    //
    float m_FloorAbove;       // +0x68
    float m_FloorDepth;       // +0x6C
    uint8_t m_bLooksForFloor; // +0x70, at the place above; else what the actor stands on counts
    uint8_t m_Unused71[3];
    tp::fnd::RelPtr<char> m_Set; // +0x74
};

static_assert(offsetof(SoundOfGround, m_Set) == 0x74);

/** @brief A sound of the book's, which the action leads. 0x1406788B0 (read). */
struct SoundOfBook
{
    static constexpr uint32_t kType = 173;

    uint32_t m_Type;
    int32_t m_Tag;
    EffectLife m_Life; // not by itself: 2 plays nothing
    uint8_t m_Unused09[3];
    EffectPlace m_Place;
    uint8_t m_bAlways; // +0x64, also when the action does not lead it
    uint8_t m_Unused65[3];
    tp::fnd::RelPtr<char> m_Name; // +0x68
};

static_assert(offsetof(SoundOfBook, m_Name) == 104);

} // namespace command

/** @brief The sounds that an action has started, or a state: they end with it. In retail snow::command::Sound::Work (0x140C20FE8). */
class SoundWork
{
public:
    /** @brief 0x140561AB0 (read), but for its limits of 8 tags with 32 sounds each. */
    void Add(int32_t Tag, SoundHandle Sound);

    /** @brief 0x140561FA0 (read). */
    void Stop(int32_t Tag) noexcept;

    /** @brief 0x1405622B0 (read). */
    void StopAll(void) noexcept;

private:
    struct Entry
    {
        int32_t m_Tag;
        SoundHandle m_Sound;
    };

    std::vector<Entry> m_Entries;
};

/** @brief The four objects of an actor that sounds come from. +0x6E920 of the player; the name is ours. */
class ActorSoundSources
{
public:
    /** @brief 0x1400DE970 (read). Nothing without a name. */
    SoundHandle Play(const ActorActionModel& Actor, command::SoundSource Source, const char* Name);

    /** @brief For those that are there, and for those that come. */
    void SetSwitch(const char* Group, const char* Value);

    /** @brief At the end of a frame: they go with the actor. A part of 0x1406C6F20 (read). */
    void Update(const ActorActionModel& Actor);

private:
    static constexpr size_t kSourceCount = 4;

    std::array<std::unique_ptr<tp::sound::GameObject>, kSourceCount> m_Objects;
    tp::sound::SwitchList m_Switches;
};

/** @brief Puts the commands for sounds into the table by type. */
void AddSoundCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

} // namespace snow
