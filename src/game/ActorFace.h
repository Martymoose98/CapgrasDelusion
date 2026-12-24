#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

#include "game/ActorMotion.h"
#include "libtp/fnd/RelPtr.h"

namespace snow
{

class MotionWork;

/** @brief What a character's face can do. 72 bytes at the end of a PlayerSetup, read in 0x140548370. The names are ours. */
struct FaceSpec
{
    static constexpr size_t kLooks = 8;
    static constexpr size_t kChoices = 2;

    /** @brief One of the two by chance, if there are two. */
    struct Motions
    {
        tp::fnd::RelPtr<char> m_Names[kChoices]; // "NIER013_facial_damage_fm"
    };

    Motions m_Looks[kLooks];
    uint32_t m_BodyCount; // motions of the body that have a look of their own; in the game's file there is none, so that is not built
    tp::fnd::RelPtr<char> m_BodyMotions;
};

static_assert(sizeof(FaceSpec) == 72);

/**
 * @brief The face of somebody who is played: it looks as things are, and the mouth moves while they speak. Two channels of motions above
 * those of the body, one for all that hangs on the head and one for the jaw. No type information; +0x3A5E0 of the actor, functions from
 * 0x140548290 to 0x140549680 (read). The names are ours, those of the looks after their motions.
 */
class ActorFace
{
public:
    /** @brief Retail's numbers. */
    enum class Look : uint8_t
    {
        Speaks = 0, // for the mouth alone
        Sad = 1,
        Relaxed = 2,
        Dead = 3,
        Hurt = 4,
        Fights = 5,
        Alert = 6,
        Usual = 7,
        None = 0xFF,
    };

    /** @brief Who asks for a look; the first of them who does gets it. */
    enum class Asker : uint8_t
    {
        Script = 0, // _SetPlayerFacialMotion
        Action = 1, // command::ActionFacialType
        State = 4,  // 2 nobody uses, and 3 is for the motions of the body
        Count = 5,
    };

    /** @brief Why the mouth moves; it does as long as there is any reason. */
    enum class Reason : uint8_t
    {
        Script = 0, // _SetUniqueActorTalkMotionFixed
        Talk = 2,
        Count = 5,
    };

    /** @brief How a look comes; below 0 as usual. */
    struct Order
    {
        float m_BlendFrames = -1.0f;
        int32_t m_Choice = -1; // which of the two motions
        float m_StartFrame = -1.0f;
    };

    static constexpr int32_t kChannelOfFace = 3; // retail's numbers: 2 is for the upper body
    static constexpr int32_t kChannelOfJaw = 4;
    static constexpr int32_t kChannels = 5;

    explicit ActorFace(ActorMotion& Motion) noexcept : m_Motion(Motion) { m_Asked.fill(Look::None); }

    ActorFace(const ActorFace&) = delete;
    ActorFace& operator=(const ActorFace&) = delete;

    /** @brief For a model that is set. The spec has to stay; without one the face stays as it is. 0x140548370 and 0x1405488C0 (read). */
    void Create(const FaceSpec* pSpec, const MotionWork& Names);

    /** @brief Nobody asks for anything any more. 0x140549030 (read). */
    void Reset(void);

    /** @brief A scene has the face for itself, until it is over. 0x140549330 (read). */
    void SetInScene(bool Value);

    /** @brief 347 of the actor: 0x140549440 (read). */
    void Ask(Asker Who, Look Wanted, const Order& How);
    void Ask(Asker Who, Look Wanted) { Ask(Who, Wanted, Order()); }

    /** @brief 348 of the actor: 0x140667CC0 (read). The look stays until something new comes. */
    void Forget(Asker Who) noexcept { m_Asked[static_cast<size_t>(Who)] = Look::None; }

    /** @brief A motion of the body begins: the look of the state comes anew. 0x140548C20 (read). */
    void OnBodyMotion(void) noexcept { m_bIsStateNew = true; }

    /** @brief 254 of the actor: 0x140548290 (read). @param OfState how things are, which retail asks one function after the other for */
    void Update(Look OfState);

    /** @brief 0x140548E60 and 0x140549620 (read). */
    void Speak(Reason Why, float Frames);
    void FallSilent(Reason Why, float Frames);

    bool IsSpeaking(void) const noexcept { return m_Reasons.any(); }
    int32_t GetMotionOf(Look Which, size_t Choice) const noexcept { return m_Looks[static_cast<size_t>(Which)][Choice]; }

private:
    void SetUp(int32_t Channel, const char* Bone, bool WithBone, float Weight);
    void SetJawWeight(float Weight, float Seconds) noexcept;

    ActorMotion& m_Motion; // +0x08
    bool m_bIsActive = false;
    std::array<Look, static_cast<size_t>(Asker::Count)> m_Asked;                          // +0x18
    std::array<std::array<int32_t, FaceSpec::kChoices>, FaceSpec::kLooks> m_Looks = {};   // +0x20
    Look m_OfState = Look::Usual;                                                         // +0x14D4
    bool m_bIsStateNew = false;                                                           // +0x14D5
    bool m_bIsInScene = false;                                                            // +0x14D6
    std::bitset<static_cast<size_t>(Reason::Count)> m_Reasons;                            // +0x14F8
};

} // namespace snow
