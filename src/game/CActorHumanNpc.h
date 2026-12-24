#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "game/CActorVehicle.h"
#include "game/CStateLive.h"
#include "game/CStateScript.h"
#include "game/HeadLook.h"
#include "game/MapSigns.h"
#include "game/ScriptState.h"
#include "game/ViewCone.h"

/** @brief Somebody who lives in a map and can be spoken to. Class name from RTTI (vtable 0x140B27238), made by 0x140146D30 (read). */
class CActorHumanNpc final : public CActorHuman
{
public:
    static constexpr int32_t kTalkCount = 2; // what the script calls 0 and 1
    static constexpr int32_t kNoTalk = -1;

    /** @brief The sizes are of 0x1401EE540 (read). */
    CActorHumanNpc(void);

    /** @brief 353: 0x14005E910 (read). */
    bool BurnsInLight(void) const noexcept override { return false; }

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

    /** @brief 243: always. */
    bool HasTurningEyes(void) const noexcept override { return true; }

    int32_t HandleMessage(const ActorMessage& Message) override;

    /**
     * @brief As high as between their eyes and with the axes of the head, but over their feet. 0x140197710 (read). Retail takes the head's
     * bone if a model of the new kind has no such place.
     */
    tp::K_MATH::CMatrix GetSightPlace(void) const noexcept override;

    /** @brief The motion in which they stand when nothing else is asked of them, and the one in which they talk. */
    void SetStanding(int32_t Motion) noexcept { m_Standing = Motion; }
    void SetTalking(int32_t Motion) noexcept { m_Talking = Motion; }

    /** @brief Ours, for trying things out: people have no numbers of their own, so no blow counts for them. With this they bleed and die. */
    void MakeMortal(int32_t Life) noexcept;

    /** @brief Speaks to them: they turn to the player if they are one who turns, then the talk begins. 0x1402FE7A0 (read). */
    void SpeakTo(const CActor& Player, int32_t Talk);

    /** @brief Who sits, lies or leans stays like that when they are spoken to: column 14 of the table, +0x16DF8. */
    void SetTurnsToTalk(bool Value) noexcept { m_bTurnsToTalk = Value; }

    /**
     * @brief How they see: they notice in the inner one, and lose out of the outer one. 0x14019D1C0 (read).
     * @param FarDistance of the outer one; retail adds both (0x1402AFFD0, read)
     */
    void SetViews(const ViewCone& Inner, const ViewCone& Outer) noexcept;

    /**
     * @brief Looks for the player, once a frame. True when they have just been noticed: that is once until they have been lost again, and
     * only if they came through the outer view. 0x140195131 (read).
     */
    bool LookFor(const CActor& Player);

    /** @brief 372: 0x1401EE3A0 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    bool IsLed(void) const noexcept override { return dynamic_cast<const CStateScript_Human*>(m_Wishes.GetCurrent()) != nullptr; }

    /** @brief Like others with a number of their own, if the model can: in 0x140311500 (read). */
    MotionNumber GetStandNumber(void) override
    {
        return HasMotion(MotionNumber::PersonStand) ? MotionNumber::PersonStand : MotionNumber::Stand;
    }

    /** @brief 386: 0x1401EFCE0 (read), but for those who speak. */
    void StandIdly(void) override;

    int32_t GetIdleMotion(void) override;

    /** @brief The same who do not turn to talk. In 0x1401ECCB0 (read). */
    bool IsSitting(void) const noexcept override { return !m_bTurnsToTalk; }

    /** @brief What they do from now on, until a script or a talk wants something else. The end of 0x1401EE540 (read). */
    void Live(const LifePlan& Plan);

    const LifePlan& GetPlan(void) const noexcept { return m_Plan; }

    /** @brief Where they look when they stand, once a script has put them somewhere else. +0x1692C. */
    void SetHomeYaw(float Yaw) noexcept { m_Plan.m_Yaw = Yaw; }

    /**
     * @brief Shows the parts that this one has out of several of a kind, and hides those that the game never shows on some models. The
     * first part of 0x1401EEBC0 (read).
     * @param Choice which of the groups 100, 200 to 900 is there: column 2 of the people's sheet; all of them below 0
     */
    void ChooseParts(std::string_view Model, int32_t Choice);

    /** @brief 157 and 158: 0x1401EFA80 and 0x1401F0D00 (read): first what they want, then how they move. */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

    /** @brief From how near the player can speak to them. +0x16DDC, which slot 417 (0x1401EE220) gives. */
    void SetTalkDistance(float Distance) noexcept { m_TalkDistance = Distance; }

    /** @brief What they sell, for the maps, or none. 0x14019FDE0 and 0x14019F640 (read). */
    void SetShop(std::optional<map_signs::Shop> Kind) noexcept { m_Shop = Kind; }
    const std::optional<map_signs::Shop>& GetShop(void) const noexcept { return m_Shop; }

    /** @brief Where they look: a talk leads it (0x1401EF2D0), or a script. */
    HeadLook& GetHeadLook(void) noexcept { return m_HeadLook; }

    static constexpr float kShowDistance = 7.5f;      // 0x140B11738
    static constexpr float kFarShowDistance = 30.0f;  // 0x140D4F0B0, for a talk of the kind 2 (0x1404DFAC0)

protected:
    void AdjustPose(float Seconds) override { m_HeadLook.Turn(Seconds, *this); }
    void OnRemove(void) override;

private:
    static constexpr int32_t kFaceChannel = 1;

    void HangTarget(float ShowDistance);
    bool Sees(const CActor& Other, const ViewCone& View) const;
    void LookAround(void);
    const CActor* FindNearestSeen(uint32_t Kinds, const ViewCone& View) const;
    void PlayTalkMotion(int32_t Number, int32_t Motion);
    bool IsStanding(void);
    void MoveLips(void);
    void StopLips(void);

    std::array<int32_t, kTalkCount> m_Talks = { kNoTalk, kNoTalk }; // +0x15A48, 0x768 bytes apart
    std::array<TalkCallback, kTalkCount> m_TalkCallbacks;           // +0x15A50 of the same
    std::optional<map_signs::Shop> m_Shop;                          // +0x150CB and +0x150CC
    bool m_bIsBusy = false;
    float m_TalkDistance = 0.0f;                                    // +0x16DDC
    bool m_bIsSpokenTo = false;
    bool m_bTurnsToTalk = true;
    HeadLook m_HeadLook;        // +0x15720
    uint32_t m_LookFrames = 0;  // retail has one count for all, and their numbers set them apart
    ViewCone m_InnerView;       // +0x15550
    ViewCone m_OuterView;       // +0x1555C
    bool m_bHasNoticed = false; // +0x16918
    bool m_bIsAware = false;    // +0x1691C

    int32_t m_Standing = tp::mot::MotionPackages::kNoMotion; // +0x16DE0, by its name
    int32_t m_Talking = tp::mot::MotionPackages::kNoMotion;  // +0x16DE8, the same

    LifePlan m_Plan; // +0x16920

    CStateMachine<CActorVehicle> m_Wishes; // +0x16E20, what they want
};
