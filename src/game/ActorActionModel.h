#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "game/ActionCommands.h"
#include "game/ActionEffects.h"
#include "game/ActionSounds.h"
#include "game/ActorFace.h"
#include "game/CActorBodyBase.h"
#include "game/FootStepPrinter.h"
#include "game/FootSteps.h"
#include "game/ModelRimFlash.h"
#include "game/MotionWork.h"

namespace snow
{

/**
 * @brief An actor whose doing comes from action files: lists of commands that play motions, wait for them, and change numbers. Class name
 * from RTTI (its functions at 0x140C88478 and, for the actions, at 0x140C88F90).
 * Retail can carry out two actions at once, the second for the upper body; that is not built.
 */
class ActorActionModel : public CActorBodyBase
{
public:
    explicit ActorActionModel(ActorActionBody& Self) noexcept
        : CActorBodyBase(ActorFace::kChannels), m_MotionWork(GetMotion()), m_Face(GetMotion()), m_Commands(Self)
    {
    }

    /** @brief 243: always. */
    bool HasTurningEyes(void) const noexcept override { return true; }

    /** @brief 236: always. */
    bool CanDissolve(void) const noexcept override { return true; }

    /** @brief One more file of actions, for a model that is set. The file has to stay. Part of 0x1406CC840 (read). */
    void AddActions(const tp::fwk::ResActionCommand& File) { m_Commands.AddFile(File); }
    void RemoveActions(void) noexcept { m_Commands.RemoveFiles(); }

    /** @brief Slot 2 of the actions: 0x140677310 (read). False without such an action; the one before then goes on. */
    bool PlayAction(const char* Name) { return m_Commands.Play(Name); }

    /** @brief Slot 4 of the actions: 0x1406775D0 (read at its callers). The motion goes on until another one begins. */
    void StopAction(void) noexcept { m_Commands.Stop(); }

    /** @brief Slot 5 of the actions: 0x140677230 (read). Whether one goes on, or a list of that name does. */
    bool IsActionPlaying(const char* Name = nullptr) const noexcept;

    /** @brief 401: 0x140671570 (read). */
    bool HasAction(const char* Name) const noexcept { return m_Commands.Has(Name); }

    const ActionCommandExecutor& GetCommands(void) const noexcept { return m_Commands; }
    MotionWork& GetMotionWork(void) noexcept { return m_MotionWork; }
    ActorFace& GetFace(void) noexcept { return m_Face; }
    const MotionWork& GetMotionWork(void) const noexcept { return m_MotionWork; }

    // For the commands.

    /** @brief 0x140677870 (read). The blend of a table that an action before has set wins over the command's own. */
    void PlayActionMotion(const char* Name, float StartFrame, float BlendFrames, float BlendCurve);
    void SetNextBlends(const command::SetBlends& Table) noexcept { m_pNextBlends = &Table; }

    /**
     * @brief Plays the motion that one of these has left under the same name, for this action or for the state, or else its own.
     * 0x14067C630 with 0x1406776E0 (read).
     */
    void PlayReservedMotion(const command::PlayReservedMotion& Command);

    /** @brief Leaves one, if there is none of the name, or takes back what is there. 0x14069CD40 (read). */
    void ReserveMotion(const command::ReserveMotion& Command);

    /**
     * @brief The next motion of an action begins with this frame and at once, whatever the action says: +0x16470 and +0x16474, which
     * 0x1406B7320 sets (read; that they are these two is inferred).
     */
    void SetNextStart(float Frame) noexcept { m_NextStart = Frame; }

    /** @brief How far the motion takes the actor along. +0x16234, +0x16238 and +0x16248. */
    void SetRootWayRate(float Rate, bool AlongStick) noexcept;
    float GetRootWayRate(void) const noexcept { return m_RootWayRate; }
    void SetRootTurnRate(float Rate) noexcept { m_RootTurnRate = Rate; }

    /** @brief And that along each axis of the world, until the next action. +0x1623C. */
    void SetRootWayScale(const tp::K_MATH::CVector& Scale) noexcept { m_RootWayScale = Scale; }

    /** @brief 339: whether the motion has reached a frame or its end. 0x140667850 (read). */
    bool IsAtFrame(float Frame) const noexcept { return m_MotionWork.GetFrame() >= Frame || m_MotionWork.HasEnded(); }

    /** @brief A flag that a command has raised and that goes with the action: 0x140677150, 0x140676F50 and 0x140677340 (read). */
    bool HasFlag(uint8_t Flag) const noexcept { return m_Flags[Flag] != nullptr; }
    const command::RaiseFlag* GetFlag(uint8_t Flag) const noexcept { return m_Flags[Flag]; }
    void RaiseFlag(const command::RaiseFlag& Command) noexcept { m_Flags[Command.m_Flag] = &Command; }
    void LowerFlag(uint8_t Flag) noexcept { m_Flags[Flag] = nullptr; }

    /** @brief The list that waits for a message, and where new ones are left. */
    const command::ReserveCallCommandList* FindMessage(const char* Name, bool Forget);
    const command::ReserveCallCommandList* FindMessageOfStateBefore(const char* Name, bool Forget);
    void LeaveMessage(const command::ReserveCallCommandList& Command, bool ForNextState);

    /** @brief Until when a command's change stays. */
    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
    };

    /** @brief How much of the motion a joint keeps. Of two for the same joint the first counts. 0x14067EB70 and 0x140565C00 (read). */
    void SetMotionShare(const char* Joint, float Share, float Seconds, Scope Until);

    /** @brief The camera's blur ends with the action, or with the state. The work of a command::CameraBlur. */
    void KeepCameraBlur(Scope Until) noexcept { m_KeepsCameraBlur[static_cast<size_t>(Until)] = true; }

    /** @brief The effects that go with the action, or with the state. */
    EffectWork& GetEffectWork(bool OfState) noexcept { return OfState ? m_StateEffects : m_ActionEffects; }
    FootStepWork& GetFootStepWork(bool OfState) noexcept { return OfState ? m_StateSteps : m_ActionSteps; }
    SoundWork& GetSoundWork(bool OfState) noexcept { return OfState ? m_StateSounds : m_ActionSounds; }
    RimFlashWork& GetRimFlashWork(bool OfState) noexcept { return OfState ? m_StateFlashes : m_ActionFlashes; }
    ActorSoundSources& GetSoundSources(void) noexcept { return m_SoundSources; }
    void SetSoundSwitch(const char* Group, const char* Value) override;

    /** @brief Where a sound of its actions comes from. 0x1406C6F20 (read); one without a weapon has it at the waist (ours). */
    virtual tp::K_MATH::CVector GetSoundPlace(command::SoundSource Source) const noexcept;

    /** @brief What sticks to its feet, for the prints: the left one, then the right one. */
    FootStepPrinter::Feet& GetFeet(void) noexcept { return m_Feet; }

    /** @brief And when the action is at its end, too: 0x140669460 (read). */
    void UpdateEffects(void) override;

    /** @brief 320: 0x140669320 (read), before an action begins. What the one before has changed goes back. */
    virtual void OnActionStart(const char* Name) noexcept;

protected:
    /** @brief 323: the way and the turn of the motion of this frame. 0x140667EB0 (read), but for a second action. */
    void AddRootWay(const tp::K_MATH::CVector& Stick) noexcept;

    /** @brief One step of the actions, before the motions go on. 0x140669510 (read). */
    void UpdateActions(float Seconds);

    /** @brief 317: a new state begins. Its messages are now those of the state before. 0x1406C2C50 (read). */
    void OnStateChange(void) noexcept;

private:
    static constexpr size_t kFlagCount = 256;

    static const command::ReserveCallCommandList* Take(MessageMap& Messages, uint32_t Hash, bool Forget);

    void EndMotionShares(Scope Until) noexcept;
    void EndCameraBlur(Scope Until) noexcept;

    MotionWork m_MotionWork;                                        // +0x163C0
    ActorFace m_Face;                                               // +0x3A5E0
    ActionCommandExecutor m_Commands;                               // +0x14450
    std::array<const command::RaiseFlag*, kFlagCount> m_Flags = {}; // retail has a list for each in the executor's map, at +0xB08
    std::array<std::map<uint32_t, const command::MotionChoice*>, 2> m_ReservedMotions; // by Scope: of the maps at +0xAF8 and +0xB28
    MessageMap m_ActionMessages;                                    // of the action, in the executor's map at +0xAF8
    MessageMap m_StateMessages;                                     // of the state, in the one at +0xB28
    EffectWork m_ActionEffects;                                     // in the map at +0xAF8 too, and the next one in that at +0xB28
    EffectWork m_StateEffects;                                      //
    FootStepWork m_ActionSteps;                                     // and the steps
    FootStepWork m_StateSteps;                                      //
    FootStepPrinter::Feet m_Feet;                                   // +0x6D724
    SoundWork m_ActionSounds;                                       // and the sounds
    SoundWork m_StateSounds;                                        //
    RimFlashWork m_ActionFlashes;                                   // and what lights up
    RimFlashWork m_StateFlashes;                                    //
    ActorSoundSources m_SoundSources;                               // +0x6E920 of the player
    std::array<MessageMap, 2> m_NextStateMessages;       // +0x143E8: the state before has left the one, this one leaves the other
    size_t m_StateNumber = 0;                            // +0x14448
    const command::SetBlends* m_pNextBlends = nullptr;   // +0x3BAE0
    const command::SetBlends::Entry* m_pBlend = nullptr; // +0x3BAE8, for the next motion
    std::optional<float> m_NextStart;                    // +0x16474
    std::array<std::vector<int32_t>, 2> m_SharedJoints;  // of the works of SetBonePhysicsRate, by Scope
    std::array<bool, 2> m_KeepsCameraBlur = {};          // likewise
    float m_RootWayRate = 0.0f;                          // +0x16234
    float m_RootTurnRate = 0.0f;                         // +0x16238
    tp::K_MATH::CVector m_RootWayScale = { 1.0f, 1.0f, 1.0f }; // +0x1623C
    bool m_bRootAlongStick = false;                      // +0x16248
};

} // namespace snow
