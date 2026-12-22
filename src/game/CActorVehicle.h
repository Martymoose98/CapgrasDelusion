#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "game/CActorBodyBase.h"
#include "game/CParamSetForVehicle.h"
#include "game/CRunner.h"
#include "game/CStateMachine.h"
#include "game/ScriptAction.h"

/**
 * @brief Who walks about by a will of their own: people, and all common enemies (46 classes by RTTI, this one's functions at 0x140B126A8).
 * A steering (CSteeringState) says how they move, their own states say what they want. Built here is what all of them share: motions by
 * number, the way and the turning, falling, and the messages. A class adds its states, and says in HandleStateMessage who hears them.
 */
class CActorVehicle : public CActorBodyBase
{
public:
    /**
     * @brief Motions that a class has under a number of its own. Those of who has two legs, out of the list that the program fills when it
     * starts (0x140005AA0, measured); the numbers go on to 60 and more, with attacks and hits.
     */
    enum class MotionNumber : int32_t
    {
        Stand = 0,
        Walk = 1,
        Dash = 2,
        Run = 3,
        RotateLeft = 4,
        TurnLeft = 5,
        PersonStand = 6, // who has a number in the scripts' table stands like this, if they can
        PersonRotateLeft = 7,
        PersonTurnLeft = 8,
        Count = 9,
    };

    /** @brief How a motion begins. */
    struct MotionWish
    {
        float m_Speed = 1.0f;        // backwards below 0
        float m_BlendSeconds = 0.4f; // retail has a table for 0 (0x1401594A0)
        float m_StartShare = 0.0f;   // where in the motion, 0 to 1
        bool m_bLoops = true;
        bool m_bAnew = false; // else one that plays already goes on
    };

    static constexpr float kTalkBlendSeconds = 0.2f; // 0x140ABEBE4, into the motions of a talk and out of them

    /** @brief 0x14019E740 (read). */
    explicit CActorVehicle(int32_t ChannelCount = kChannels) noexcept;

    CRunner& GetRunner(void) noexcept { return m_Runner; }

    /** @brief How it moves. +0x15898. */
    CStateMachine<CActorVehicle>& GetSteering(void) noexcept { return m_Steering; }

    /** @brief Life, attack and the rest. They count only for who has been given them, with SetParameters: enemies. +0x150E8. */
    CParamSetForVehicle& GetNumbers(void) noexcept { return m_Numbers; }

    /** @brief 372: 0x14005E910 (read) hears nothing. @return whether the message was for it */
    virtual bool HandleStateMessage(const StateMessage& /*Message*/) { return false; }

    /** @brief How it stands when nothing else is asked for: 0x140311500 (read). */
    virtual MotionNumber GetStandNumber(void) { return MotionNumber::Stand; }

    /** @brief The motion of who has nothing to do, among those of the model. People may have one of their own for it. */
    virtual int32_t GetIdleMotion(void) { return FindNumber(GetStandNumber()); }

    /** @brief Whether it cannot turn step by step, because it sits or lies. */
    virtual bool IsSitting(void) const noexcept { return false; }

    /** @brief Stops, and stands like that. 382 for most, 386 for people: 0x14019CCD0 and 0x1401EFCE0 (read). */
    virtual void StandIdly(void) { PlayIndexAndStop(FindNumber(GetStandNumber()), {}); }

    /**
     * @brief Tells the states what a script wants, as long as it leads: 0x1406F5C70, 0x140704540 and their like (read). Somebody who is not
     * led does not hear it, and then the script is told at once that it is done, which is ours.
     */
    void DoForScript(const snow::ScriptAction& Action);

    /** @brief Whether a script leads from now on. 0x1406E8840 and 0x1407073E0 (read). */
    void SetScriptMode(bool IsOn);

    bool HasMotion(MotionNumber Number);

    /** @brief 379 and 383: a motion by its number, or by its place among those of the model. 0x140194F90 (read). */
    bool PlayNumber(MotionNumber Number, const MotionWish& Wish);
    bool PlayIndex(int32_t Motion, const MotionWish& Wish);

    /** @brief 384: the same, and it moves no more. 0x14019CE20 (read). */
    bool PlayIndexAndStop(int32_t Motion, const MotionWish& Wish);

    /** @brief 157: 0x14019B090 (read), but for what enemies look for. */
    bool ExecuteFourth(float Seconds) override;

    /** @brief 158: 0x14019D400 (read): it turns, the next steering comes, it falls. */
    void UpdateModel(float Seconds) override;

    /** @brief 167: 0x140199300 (read): the states hear of it. */
    void OnTouch(CActor& Other) override;

    /** @brief The area of the map's table that it does not leave for long; below 0 it may go anywhere. 0x1402A63F0 (read). */
    void SetMoveArea(int32_t Area) noexcept { m_MoveArea = Area; }

    /** @brief Where to go when it has left the area: to where it was put, if that is in there, else to the middle. 0x140197FB0 (read). */
    tp::K_MATH::CVector GetHome(const tp::K_MATH::CVector& Start) const;

protected:
    /** @brief 166: 0x140199400 (read): the states hear of it. */
    void OnWall(const CollisionHit& Wall) override;

    static constexpr int32_t kChannels = 2;

    int32_t FindNumber(MotionNumber Number);

private:
    /** @brief 0x1402A61F0 (read). */
    bool IsInMoveArea(void) const;

    int32_t m_MoveArea = -1;
    std::array<std::optional<int32_t>, static_cast<size_t>(MotionNumber::Count)> m_MotionsByNumber; // looked for once
    CParamSetForVehicle m_Numbers;          // +0x150E8
    CRunner m_Runner;                       // +0x15400
    CStateMachine<CActorVehicle> m_Steering; // +0x15898
};

/** @brief Who has two legs: people and the shades that look like them. Class name from RTTI (its functions at 0x140B1F8A0). */
class CActorHuman : public CActorVehicle
{
public:
    using CActorVehicle::CActorVehicle;
};
