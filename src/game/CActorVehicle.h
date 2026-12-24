#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

#include "game/CActorBodyBase.h"
#include "game/CAttacker.h"
#include "game/CParamSetForVehicle.h"
#include "game/CRunner.h"
#include "game/CStateMachine.h"
#include "game/OwnEffects.h"
#include "game/ScriptAction.h"

/**
 * @brief Who walks about by a will of their own: people, and all common enemies (46 classes by RTTI, this one's functions at 0x140B126A8).
 * A steering (CSteeringState) says how they move, their own states say what they want. Built here is what all of them share: motions by
 * number, the way and the turning, falling, and the messages. A class adds its states, and says in HandleStateMessage who hears them.
 */
class CActorVehicle : public CActorBodyBase
{
public:
    /** @brief 101: over the head. 0x140196EC0 (read), but for the place that some have of their own (+0x15070). */
    tp::K_MATH::CVector GetMarkerPlace(void) const noexcept override;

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
        Land = 9,
        FirstAttack = 10, // to 15
        GuardStand = 16,
        GuardWalkAhead = 17,
        GuardWalkLeft = 18,
        GuardHeld = 19,
        GuardBroken = 20,
        GuardRotateLeft = 21,
        GuardTurnLeft = 22,

        // Being hit, by the side it came from; of those to the left and right there are two each.
        DamageSmallBehind = 23,
        DamageSmallLeft = 24,
        DamageSmallRight = 26,
        DamageMiddleBehind = 28,
        DamageMiddleLeft = 29,
        DamageMiddleRight = 31,
        FallFromFront = 33,
        LieFromFront = 34,
        RiseFromFront = 35,
        DieFromFront = 36, // on the ground
        FallFromBehind = 37,
        LieFromBehind = 38,
        RiseFromBehind = 39,
        DieFromBehind = 40,
        FirstBlown = 41, // through the air; then its landing, how it lies, gets up and dies
        SecondBlown = 46,
        Die = 51,
        DieOther = 52,
        FallOn = 53,
        Faint = 54,
        Flick = 55, // its blow has met a guard just in time
        StandOther = 56,
        FirstInAir = 57, // to 60, being hit there
        StepStand = 61,
        StepBack = 62,
        StepLeft = 63,
        StepRight = 64,
        FirstOwn = 65, // from here on each class has its own
        BlowOfThrower = 68,
        Count = 78, // of the classes 41 to 43, which have the most
    };

    /** @brief What the hits of this frame have done to it. The bits of +0x15888; the names are ours. */
    enum class HitFlag : uint32_t
    {
        GuardHeld = 0x2,
        GuardBroken = 0x4,
        Staggers = 0x8,
        Thrown = 0x10,
        ThrownFar = 0x20,
        Middle = 0x40,
        Heavy = 0x80,
        Crushed = 0x200,
        LifeKept = 0x400,
    };

    /** @brief How a motion begins. */
    struct MotionWish
    {
        float m_Speed = 1.0f;        // backwards below 0
        float m_BlendSeconds = 0.4f; // retail has a table for 0 (0x1401594A0)
        float m_StartShare = 0.0f;   // where in the motion, 0 to 1
        float m_StartFrame = 0.0f;   // the same as a number of a frame, if there is no share
        bool m_bLoops = true;
        bool m_bAnew = false; // else one that plays already goes on
    };

    static constexpr float kTalkBlendSeconds = 0.2f; // 0x140ABEBE4, into the motions of a talk and out of them

    /** @brief 0x14019E740 (read). */
    explicit CActorVehicle(int32_t ChannelCount = kChannels) noexcept;

    CRunner& GetRunner(void) noexcept { return m_Runner; }
    const CRunner& GetRunner(void) const noexcept { return m_Runner; }

    /** @brief How it moves. +0x15898. */
    CStateMachine<CActorVehicle>& GetSteering(void) noexcept { return m_Steering; }

    /** @brief The part of its life that it still has; all of it for who has no numbers. 0x1400B5890 (read at its callers). */
    float GetLifeShare(void) const noexcept override;

    /** @brief 0x140197E90 and 0x140197EA0 (read). */
    int32_t GetExperience(void) const noexcept override { return m_Numbers.GetExperience(); }
    int32_t GetMagicOfDeath(void) const noexcept override { return m_Numbers.GetMagicOfDeath(); }

    /** @brief Life, attack and the rest. They count only for who has been given them, with SetParameters: enemies. +0x150E8. */
    CParamSetForVehicle& GetNumbers(void) noexcept { return m_Numbers; }
    const CParamSetForVehicle& GetNumbers(void) const noexcept { return m_Numbers; }

    /** @brief With its model, its place and its numbers it begins to do something. A part of 162 (0x1400E2170). */
    virtual void Begin(void) {}

    /** @brief How an enemy behaves, out of its row in the tables: EnemyParam. At +0x16DB0. */
    struct Habits
    {
        float m_SightDistance = 0.0f; // metres
        float m_SightAngle = 0.0f;    // degrees, all of it (inferred)
        float m_Eagerness = -1.0f;    // percent
        float m_AttackWish = 0.0f;
        float m_FarAttackWish = 0.0f;
        float m_EvadeChance = 0.0f;   // percent: that it steps aside from a blow
        int32_t m_BlowsToFall = 0; // of a giant
        float m_SpecialChance = 0.0f; // percent
        int32_t m_DropRow = -1;       // of the table of what is left, DropItems'

        // Of the classes 41 to 43 alone: the marks of the later parts of the fight, in percent of the life as m_BlowsToFall, and at which
        // shares of the life the parts change (0x1401DCFC0).
        std::array<int32_t, 2> m_LaterMarks = {};
        std::array<float, 3> m_LifeShares = {};
    };

    /** @param Variant the last digit of its model's name, by which classes tell their models apart. +0x150B0 */
    void SetHabits(const Habits& New, int32_t Variant) noexcept;
    const Habits& GetHabits(void) const noexcept { return m_Habits; }
    int32_t GetVariant(void) const noexcept { return m_Variant; }

    /** @brief Whoever it is after, as long as they live. In the place of the list at +0x15568, which was not read: ours knows only the
     * player, whom it sees or who has hit it. */
    const CActor* FindTarget(void);

    /**
     * @brief The player, if it sees them now: so far as its eyes reach or farther, and no wall is between. 0x1402B0500 and 0x1402B0710
     * (read), of whose angle up and down nothing is built.
     */
    const CActor* FindInSight(float Farther = 1.0f);

    /** @brief Knows of somebody from now on. 0x14019CF70 (read). */
    void SetTarget(const CActor& Whom) noexcept { m_Target = Whom.GetHandle(); }

    /** @brief It is after somebody no longer. 0x14019D000 (read). */
    void ForgetTarget(void) noexcept { m_Target = {}; }

    /** @brief Whether whom it is after is so near that it does not mind its area. In 0x14019B090 (read). */
    bool IsNearTarget(void) const noexcept;

    /** @brief A throw of the dice. 0x1402A41F0 (read). */
    bool WantsToAttack(void) const noexcept { return WantsTo(m_Habits.m_AttackWish); }

    /** @brief The same for something that reaches further. 0x1402A4110 (read). */
    bool WantsToAttackFromAfar(void) const noexcept { return WantsTo(m_Habits.m_FarAttackWish); }

    /**
     * @brief For so long it is in a rage: it wants to strike a quarter more often, and waits less. Slots 114 and 115 with the number 3
     * (0x1400FC050 and 0x1400FCF80, read at their callers), where it is one of the things that can befall anybody for a time.
     */
    void Enrage(float Seconds) noexcept { m_RageSeconds = std::max(m_RageSeconds, Seconds); }
    bool IsEnraged(void) const noexcept { return m_RageSeconds > 0.0f; }
    static constexpr float kRageFactor = 1.25f; // 0x140B1418C

    CAttacker& GetAttacker(void) noexcept { return m_Attacker; }

    /**
     * @brief Something pushes it: so many metres in 1/60 s at first, and less by a part of it in each. 0x1400E3920, 0x1400DBCC0 and
     * 0x1400DC340 (read); every actor of retail's can be pushed.
     */
    void SetPush(const tp::K_MATH::CVector& Way, float Rate) noexcept;
    void ClearPush(void) noexcept { m_Push = {}; }

    /** @brief Something throws it up: metres in 1/60 s, which gravity takes away again. */
    void SetRiseSpeed(float Speed) noexcept { m_RiseSpeed = Speed; }
    float GetRiseSpeed(void) const noexcept { return m_RiseSpeed; }
    const tp::K_MATH::CVector& GetPush(void) const noexcept { return m_Push; }

    /** @brief 173: 0x140199240 (read): its states hear of it. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief Effects that go along with it. +0x288. */
    OwnEffects& GetOwnEffects(void) noexcept { return m_OwnEffects; }

    /** @brief The name of a motion that each class has for itself; null for one that is the same for all. */
    virtual const char* GetOwnMotionName(MotionNumber /*Number*/) const noexcept { return nullptr; }

    /**
     * @brief 331: what it strikes with in this frame of a motion.
     * @return false for nothing. Then the next hit is a new blow.
     */
    virtual bool GetAttackHits(CAttacker::Hits& /*Hits*/, MotionNumber /*Motion*/, float /*Frame*/) const { return false; }

    /** @brief 332: the effects that go along with the blow of a motion. 0x14005E910 (read) says none. */
    virtual bool GetAttackTrails(CAttacker::Trails& /*Trails*/, MotionNumber /*Motion*/) const { return false; }

    /** @brief The number of the motion that plays, if it was begun by one, and how far it is. +0x8CC0. */
    std::optional<MotionNumber> GetPlayingNumber(void) const noexcept { return m_PlayingNumber; }
    float GetMotionFrame(void);

    /** @brief 337: 0x1401DE910 (read) for who has two legs. */
    bool IsStriking(void) const noexcept override;

    /** @brief 340: whether it is on the ground, by the motion that plays. 0x1401DE930 (read) for who has two legs. */
    virtual bool IsDown(void) const noexcept;

    bool HasHitFlag(HitFlag Which) const noexcept { return (m_HitFlags & static_cast<uint32_t>(Which)) != 0; }

    /** @brief 366 and 367: how much life a hit has to cost until it flinches, or falls down. 0x14019F240 and 0x14019F200 (read). */
    int32_t GetLifeToFlinch(void) const noexcept;
    int32_t GetLifeToFall(void) const noexcept;

    /** @brief 111 and 112: on the ground after a fall. +0x15905. */
    bool IsLying(void) const noexcept { return m_bIsLying; }
    void SetLying(bool Value) noexcept { m_bIsLying = Value; }

    /** @brief Whether the motion of the whole body is at its end: in 0x1401A6270 (read). */
    bool HasMotionEnded(void);

    /** @brief 236: always. */
    bool CanDissolve(void) const noexcept override { return true; }

    /**
     * @brief Comes out of nothing, instead of being there at once: +0x143C0 and +0x143C4, which 0x14041F300 sets (read).
     * @param Seconds so long nobody sees it, nothing hits it, and it does nothing
     * @param Fades then it takes shape little by little: 404, 0x140194160 (read)
     */
    void ComeForth(float Seconds, bool Fades);

    /** @brief 405: it begins to fade away, which is heard. 0x1401940E0 (read), but for an effect that only scripts can give it. */
    void FadeAway(void) const;

    /** @brief What of its sounds and effects goes by how large its kind is. */
    enum class Bulk : int32_t
    {
        Small = 0,
        Middle = 1,
        Large = 2,
    };

    Bulk GetBulk(void) const noexcept { return m_Bulk; }

    /** @brief It has no life any more, though nothing has hit it. */
    void Kill(void);

    /** @brief 353: whether light hurts it. 0x14003EA60 (read): all but people, companions, animals, crates and the classes 41 to 43. */
    virtual bool BurnsInLight(void) const noexcept { return true; }

    /**
     * @brief It is in the light. Message 61 in 0x140199A50, at 0x140199DBB (read), but for the kind that suffers less the less life it has.
     * @param Share of all of its life
     */
    void Burn(float Share);

    /** @brief It is done with everything: the next frame is without it. +0x14FDC. */
    void Vanish(void) noexcept { m_bHasVanished = true; }
    bool HasVanished(void) const noexcept { return m_bHasVanished; }

    /** @brief 372: 0x14005E910 (read) hears nothing. @return whether the message was for it */
    virtual bool HandleStateMessage(const StateMessage& /*Message*/) { return false; }

    /** @brief 181: 0x14019ABF0 (read), but only what is about its end, and to be used; the others say so when a script sends them. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Value) override;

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

    /** @brief 6: 0x14019C380 and 0x1401AABA0 (read): its states begin again as they do by themselves, and no script leads any more. */
    void ResetStatus(void) noexcept override;

    /** @brief Whether a script leads it. */
    virtual bool IsLed(void) const noexcept { return false; }

    /** @brief Whether a script leads from now on. 0x1406E8840 and 0x1407073E0 (read). */
    void SetScriptMode(bool IsOn);

    /**
     * @brief 43 and 47, and 40 to 42, which set them: 0x14019F980 and 0x14019F870, 0x14019FF20 to 0x14019FF60 (read). Who has yet to come
     * forth is not there for the others.
     */
    bool IsSolid(void) const noexcept override { return m_bIsSolid && !IsToCome(); }
    bool KeepsOthersOut(void) const noexcept override { return m_bKeepsOthersOut && !IsToCome(); }
    void SetSolid(bool Value) noexcept { m_bIsSolid = Value; }
    void SetKeepsOthersOut(bool Value) noexcept { m_bKeepsOthersOut = Value; }

    void SetInWay(bool Value) noexcept override
    {
        SetSolid(Value);
        SetKeepsOthersOut(Value);
    }

    /** @brief 105 and 313, which sets it: 0x14019F950 and 0x14019FEF0 (read). */
    bool IsFlying_maybe(void) const noexcept override { return m_bIsFlying; }
    void SetFlying(bool Value) noexcept { m_bIsFlying = Value; }

    /** @brief 75: 0x14019F930 (read). */
    bool IsInAir(void) const noexcept override { return m_FloorDistance != 0.0f; }

    /** @brief 167 and 168: its states hear of it. 0x140199300 and 0x14019B050 (read). */
    void OnTouch(CActor& Other) override;
    void OnBlocked(CActor& Other) override;

    /** @brief 169: 0x140199340 (read), but for the list of who is near that some classes keep (+0x15918). */
    void OnNear(CActor& Other) override;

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
    void LastUpdate(float Seconds) override;

    /** @brief The area of the map's table that it does not leave for long; below 0 it may go anywhere. 0x1402A63F0 (read). */
    void SetMoveArea(int32_t Area) noexcept { m_MoveArea = Area; }

    /** @brief Where to go when it has left the area: to where it was put, if that is in there, else to the middle. 0x140197FB0 (read). */
    tp::K_MATH::CVector GetHome(const tp::K_MATH::CVector& Start) const;

protected:
    void SetBulk(Bulk Value) noexcept { m_Bulk = Value; }
    /** @brief Whether it has yet to come forth. */
    bool IsToCome(void) const noexcept { return m_SecondsToCome > 0.0f; }

    /** @brief 166: 0x140199400 (read): the states hear of it. */
    void OnWall(const CollisionHit& Wall) override;

    /** @brief 171: 0x14019A230 with 374, 0x14019B5B0 (read), but for shields of magic and sparks. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief 174: 0x1401990B0 (read): from now on nobody counts it, and nothing hits it. */
    void OnDeath(void) override;

    static constexpr int32_t kChannels = 2;

    int32_t FindNumber(MotionNumber Number);

private:
    /** @param Wish in percent, beside its eagerness; without one it never wants to */
    bool WantsTo(float Wish) const noexcept;

    /** @brief 0x1402A61F0 (read). */
    bool IsInMoveArea(void) const;

    /** @brief The smoke of who burns, and its hiss, for as long as it does. In 0x14019B390 (read). */
    void ShowBurning(void);

    float m_BurnedShare = 0.0f;                   // +0x158F4, of all its life, which it has yet to lose
    bool m_bBurns = false;                        // +0x158F0, in this frame
    tp::effect_lib::CEffectHandle m_BurnEffect;
    SoundHandle m_BurnSound;
    int32_t m_MoveArea = -1;
    void RaiseHitFlags(const DamageInfo& Hit, const DamageResult& Result) noexcept;

    void TakeShape(void);
    void UpdatePush(float Frames) noexcept;

    /** @brief One of the sounds that every bulk has. @param Small the number of the small ones' */
    void PlayBulkSound(uint32_t Small) const;
    void UpdateComing(float Seconds);

    std::array<std::optional<int32_t>, static_cast<size_t>(MotionNumber::Count)> m_MotionsByNumber; // looked for once
    std::optional<MotionNumber> m_PlayingNumber; // +0x8CC0
    CAttacker m_Attacker;
    Habits m_Habits;
    int32_t m_Variant = 0;       // +0x150B0
    Handle m_Target;
    bool m_bIsFlying = false;               // +0x150C0
    bool m_bIsSolid = true;                 // +0x150C4
    bool m_bKeepsOthersOut = true;          // +0x150C5
    uint32_t m_HitFlags = 0;     // +0x15888
    bool m_bIsLying = false;     // +0x15905
    bool m_bHasVanished = false; // +0x14FDC
    bool m_bTakesShape = false;  // +0x143C4
    float m_SecondsToCome = 0.0f;  // +0x143C0
    float m_SecondsToShape = 0.0f; // +0x143C8
    float m_RageSeconds = 0.0f;
    tp::K_MATH::CVector m_Push;    // +0x240
    float m_PushRate = 0.0f;       // +0x260
    OwnEffects m_OwnEffects;       // +0x288
    Bulk m_Bulk = Bulk::Small;     // +0x150B4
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
