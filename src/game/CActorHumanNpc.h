#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/CActorModelBase.h"
#include "game/ScriptState.h"
#include "game/ViewCone.h"

/**
 * @brief Somebody who lives in a map and can be spoken to. Class name from RTTI (vtable 0x140B27238), made by 0x140146D30 (read). Not
 * built: what they do by themselves, which a small program in their PACK says (tagscript).
 */
class CActorHumanNpc final : public CActorModelBase
{
public:
    static constexpr int32_t kTalkCount = 2; // what the script calls 0 and 1
    static constexpr int32_t kNoTalk = -1;

    CActorHumanNpc(void) noexcept : CActorModelBase(kChannels) { SetKind(Kind_Person); }

    /**
     * @brief What is said when the player speaks to them; kNoTalk takes it away. With the first one there the button can be used.
     * 0x14019C600 and 0x140195D80 (read).
     * @param ShowDistance how far away the marker shows, which depends on the kind of talk
     */
    void SetTalk(int32_t Slot, int32_t Talk, float ShowDistance = kShowDistance);
    int32_t GetTalk(int32_t Slot) const noexcept;

    /** @brief A function of the script in the place of a talk, for the same occasions. 0x14019C3E0 (read). */
    struct TalkCallback
    {
        std::string m_Function; // empty: none
        ScriptValues m_Arguments;
    };

    /** @brief Takes the talk of that slot away; a new talk takes the function away. */
    void SetTalkCallback(int32_t Slot, const TalkCallback& New, float ShowDistance = kShowDistance);
    const TalkCallback& GetTalkCallback(int32_t Slot) const noexcept { return m_TalkCallbacks[static_cast<size_t>(Slot)]; }

    /**
     * @brief Whether the script is busy with them: from the call of its function until it says that it is over, nobody can speak to them.
     * Retail has a state for it (CStateEventTalk_Human), which the messages 0x4E and 0x4F end.
     */
    void SetBusy(bool IsBusy) noexcept { m_bIsBusy = IsBusy; }
    bool IsBusy(void) const noexcept { return m_bIsBusy; }

    /** @brief True once after the player has spoken to them. Ours: retail begins the talk where the message arrives. */
    bool TakeSpokenTo(void) noexcept;

    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief The motion in which they stand when nothing else is asked of them, and the one in which they talk. */
    void SetStanding(int32_t Motion) noexcept { m_Standing = Motion; }
    void SetTalking(int32_t Motion) noexcept { m_Talking = Motion; }

    /**
     * @brief How they see: they notice in the inner one, and lose out of the outer one. 0x14019D1C0 (read).
     * @param FarDistance of the outer one; retail adds both (0x1402AFFD0, read)
     */
    void SetViews(const ViewCone& Inner, const ViewCone& Outer) noexcept;

    /**
     * @brief Looks for the player, once a frame. True when they have just been noticed: that is once until they have been lost again, and
     * only if they came through the outer view. 0x140195131 (read).
     */
    bool LookFor(const CActorModelBase& Player);

    /** @brief ScriptActors::PlayMotion with the number of the motion; without one it is over at once. */
    void PlayForScript(int32_t Motion, int32_t Count, const char* pFunction);

    /**
     * @brief Between the two the script says what they do, thing after thing, and they do nothing by themselves. Retail tells their state
     * machine so, with 0x1D and 0x14: 0x14070B2B0 and 0x1406E8BC0 (read). At the end they stand again as they did (inferred).
     */
    void SetScriptMode(bool IsOn);
    bool IsInScriptMode(void) const noexcept { return m_bIsInScriptMode; }

    /** @brief From how near the player can speak to them. +0x16DDC, which slot 417 (0x1401EE220) gives. */
    void SetTalkDistance(float Distance) noexcept { m_TalkDistance = Distance; }

    static constexpr float kShowDistance = 7.5f;      // 0x140B11738
    static constexpr float kFarShowDistance = 30.0f;  // 0x140D4F0B0, for a talk of the kind 2 (0x1404DFAC0)

protected:
    bool ExecuteThird(float Seconds) override;
    void OnRemove(void) override;

private:
    static constexpr int32_t kChannels = 2;
    static constexpr int32_t kFaceChannel = 1;

    void HangTarget(float ShowDistance);
    bool Sees(const CActorModelBase& Other, const ViewCone& View) const;
    void TalkWith(void);
    void StopTalking(void);

    std::array<int32_t, kTalkCount> m_Talks = { kNoTalk, kNoTalk }; // +0x15A48, 0x768 bytes apart
    std::array<TalkCallback, kTalkCount> m_TalkCallbacks;           // +0x15A50 of the same
    bool m_bIsBusy = false;
    float m_TalkDistance = 0.0f;                                    // +0x16DDC
    bool m_bIsSpokenTo = false;
    bool m_bIsInScriptMode = false;

    ViewCone m_InnerView;       // +0x15550
    ViewCone m_OuterView;       // +0x1555C
    bool m_bHasNoticed = false; // +0x16918
    bool m_bIsAware = false;    // +0x1691C

    int32_t m_Standing = tp::mot::MotionPackages::kNoMotion;
    int32_t m_Talking = tp::mot::MotionPackages::kNoMotion; // +0x16DE8, by its name
    int32_t m_ScriptMotion = tp::mot::MotionPackages::kNoMotion;
    int32_t m_ScriptCount = 0;     // how often it still plays
    bool m_bWaitsForEnd = false;   // of a motion that a script has asked for
    std::string m_ScriptFunction;  // called then
};
