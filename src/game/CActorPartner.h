#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "game/CActorBodyBase.h"
#include "game/HeadLook.h"
#include "game/OwnEffects.h"
#include "game/ScriptAction.h"
#include "game/TalkGestures.h"
#include "game/WayTrail.h"
#include "libtp/mot/Damping.h"

namespace snow
{
class ActorPlayable;
}

/**
 * @brief Somebody who goes along with the player. Class name from RTTI (vtable 0x140AE87D8): CActorKaine, and CActorSnow and CActorSnowB
 * for Emil, come from it. They are no people of the maps (CActorVehicle): what they do is a number, with a function for each. Built is how
 * they go along: they stay near the player, walk about a little, follow, jump, and do what a script says; and a fight mode of their own
 * (CActorPartnerFight.cpp). Not built: fighting beside the player, and the three ways to do that between which the player can choose
 * (+0x1515C).
 */
class CActorPartner : public CActorBodyBase
{
public:
    /** @brief Effects that a script has them carry along. */
    OwnEffects& GetOwnEffects(void) noexcept { return m_OwnEffects; }

    /** @brief 157, as everybody. */
    void LastUpdate(float Seconds) override;

    /** @brief +0x15108. Retail's numbers; the functions are at 0x142D2D740. The names are ours. */
    enum class State : int32_t
    {
        Stay = 0,
        Approach = 1, // somebody to fight
        Strike = 4,
        Watch = 6,   // on guard
        Thrown = 10, // or reels
        Down = 12,
        Follow = 13,
        Jump = 14,
        Stroll = 15,
        Script = 17,
        AlongWall = 18, // until there is a way past it
        Roll = 20,      // over or through what is in the way
        Step = 21,      // aside from a blow
        Shoot = 23,
        ShootStrongly = 24,
    };

    /** @brief +0x15E94, which scripts set. */
    enum class FightMode : int32_t
    {
        WithPlayer = 0,
        Unknown1 = 1,
        Own = 2,
    };

    static constexpr int32_t kBlowCount = 9;

    /** @brief 0x140143940 (read). */
    void SetFightMode(FightMode New) noexcept;
    FightMode GetFightMode(void) const noexcept { return m_FightMode; }

    /** @brief A level that stays, counted from 0, or below 0 that of the player. 0x140702C30 with 341, 0x140170A10 (read). */
    void SetFixedLevel(int32_t Level) noexcept;

    /** @brief What the gauge shows, and what scripts wait for. */
    float GetLifeShare(void) const noexcept override;

    /** @brief 70: 0x14013C7D0 (read). */
    uint32_t GetTargets(void) const noexcept override { return m_FightMode == FightMode::WithPlayer ? Kind_Enemy : Kind_Player; }

    /** @brief 171: 0x140140370 (read), for a fight mode of their own: they step aside, hold their guard, or reel. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief The first part of such a fight: a script forbids magic, and hardly any life is lost. 0x14013D940 (read). */
    bool IsInFirstPart(void) const noexcept;

    /** @brief A chain of blows. @param Last the number before which it ends. 0x140144AE0 and 0x140143CD0 (read) */
    void StartBlows(int32_t First, int32_t Last);
    int32_t GetBlow(void) const noexcept { return m_Blow; }

    CActorPartner(void) noexcept;

    /** @brief 243: always. */
    bool HasTurningEyes(void) const noexcept override { return true; }
    bool ThrowsLampShadowAtFirst(void) const noexcept override { return true; }

    State GetState(void) const noexcept { return m_State; }
    const WayTrail& GetTrail(void) const noexcept { return m_Trail; }

    /** @brief At the start of a map: whom they go after. 0x14016E850 (read). */
    void Accompany(const CActor& Player) noexcept;

    /** @brief Stays inside one of the places that the scripts watch; below 0 for no such place. 352: 0x140170530 (read). */
    void SetMoveArea(int32_t Area) noexcept;

    /** @brief _SetKaineEnableJump. */
    void SetMayJump(bool Value) noexcept { m_bMayJump = Value; }

    /** @brief What a script wants of them. None sets them free. 350: 0x140170AC0 (read). */
    void DoForScript(snow::ScriptAction Action);
    bool IsLedByScript(void) const noexcept { return m_Action.m_Kind != snow::ScriptAction::Kind::None; }

    HeadLook& GetHeadLook(void) noexcept { return m_HeadLook; }

    /** @brief Is somewhere near the player at once. 0x140171260 (read). */
    void AppearNearPlayer(void);

    float GetRadius(void) const noexcept override { return kRadius; }

    /**
     * @brief 43 and 47: 0x14016EA10 (read), and 40, which sets the switch: 0x140170850. While a script leads they go through everybody, if
     * it does not want them in the way. Not built: a switch that only Kaine has (+0x15C71).
     */
    bool IsSolid(void) const noexcept override { return m_bIsAlwaysInWay || (m_bIsInWay && !IsLedByScript()); }
    void SetAlwaysInWay(bool Value) noexcept { m_bIsAlwaysInWay = Value; }

    /** @brief 6: 0x140170690 and 0x1401435B0 (read in parts): no script leads them any more. */
    void ResetStatus(void) noexcept override
    {
        CActorBodyBase::ResetStatus();
        DoForScript({});
    }

    // What scripts allow and forbid. Nothing that is built of them asks for the first three yet.
    void SetMayAttack(bool Value) noexcept { m_bMayAttack = Value; }          // +0x15B1C, and for Kaine 0x142CA6CD9
    void SetMayUseMagic(bool Value) noexcept { m_bMayUseMagic = Value; }      // 0x142CA6CDA
    void SetNeverLeavesArea(bool Value) noexcept { m_bNeverLeavesArea = Value; } // +0x15B10
    void SetMayWarp(bool Value) noexcept { m_bMayWarp = Value; }              // 0x142CA6D18, the other way round
    bool KeepsOthersOut(void) const noexcept override { return IsSolid(); }
    void SetInWay(bool Value) noexcept override { m_bIsInWay = Value; }
    bool IsInAir(void) const noexcept override { return m_FloorDistance > 0.0f; }

    /** @brief 13 and 14: 0x14016DDB0 and 0x14016E790 (read): the walls for the computer's actors do not count for them. */
    uint32_t GetWallGroups(void) const noexcept override;
    uint32_t GetCeilingGroups(void) const noexcept override;

    /** @brief _SetPartnerCheckAICollision, for all of them: now those walls count, too. 0x14435B018. */
    static void SetHeedsComputerWalls(bool Value) noexcept { s_bHeedsComputerWalls = Value; }

    /** @brief 199 and 200: 0x140170A30 and 0x140171610 (read). */
    void SetMatrix(const tp::K_MATH::CMatrix& Matrix) noexcept override;
    void PlaceAt(const tp::K_MATH::CMatrix& Matrix, bool OnFloor) override;

    void PrepareExecute(float Seconds) override;
    void StandWhileHeld(void);

    /** @brief 9: 0x140134940 (read): along the walls, not up to them, and on the floor. */
    bool CollideWithLevel(float Seconds, uint32_t Frame) override;

    /** @brief 12: 0x14013D850 (read): who rolls goes through everything. */
    bool CollidesWithLevel(void) const noexcept override { return m_State != State::Roll; }

    /**
     * @brief 204: 0x140144F40 (read), but for the blows during which retail does not look: nobody walks on where the ground is too far
     * below, and whoever has lost the ground under their feet jumps.
     */
    void ApplyWay(void) noexcept override;

    /** @brief 180: 0x14016F7D0 (read), but for what they get of a victory. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief _SetUniqueActorTalkMotionFixed: they go on doing what they do while they talk. +0x15B1D. */
    void SetKeepsMotionInTalks(bool Value) noexcept { m_bKeepsMotionInTalks = Value; }

    /** @brief 167: 0x14013F570 (read), as long as nobody is to be fought: who stands walks on, who strolls turns away. */
    void OnTouch(CActor& Other) override;

protected:
    /** @brief Motions that have a number in retail, by what they are for. */
    enum class Move
    {
        Stand,
        Walk,
        Dash,
        Turn,
        JumpStart,
        JumpFirst,
        JumpAgain,
        JumpEnd,
        LookRound, // while a script turns them
        Roll,
        FirstBlow, // nine of them, one after the other
        LastBlow = FirstBlow + 8,
        GuardStand,
        GuardTurn, // to the left; to the right it runs backwards
        GuardHit,
        GuardBreak,
        StepBack,
        StepLeft,
        StepRight,
        ReelBack,
        ReelLeft,
        ReelRight,
        ReelMoreLeft,
        ReelMoreRight,
        FallFromAhead, // by a hit from there
        FallFromBehind,
        RiseAfterAhead,
        RiseAfterBehind,
        Blown, // off the feet
        BlownRecovers,
        Magic,
        StrongMagicBegins,
        StrongMagic,
        Count,
    };

    /** @brief The end of a motion's name: retail has a list of names for each model, at 0x141101BC0. */
    virtual const char* GetMotionName(Move Which) const noexcept = 0;

    /** @brief 338, 339 and 356: a gesture for a talk, how they stand after it, and whether a script forbids it. Without a name: none. */
    virtual const char* GetTalkMotion(void) const noexcept { return nullptr; }
    virtual const char* GetMotionAfterTalk(void) const noexcept { return nullptr; }
    virtual bool IsTalkingStill(void) const noexcept { return false; }

    bool ExecuteThird(float Seconds) override;
    bool ExecuteFourth(float Seconds) override;
    void AdjustPose(float Seconds) override;
    void OnLanding(const CollisionHit& Floor) override;
    void OnWall(const CollisionHit& Wall) override;

    /** @brief 178: 0x1401435A0 (read): nobody of them drowns. */
    void OnDeadlyGround(const CollisionHit& /*Ground*/) override { AppearNearPlayer(); }

private:
    /** @brief A motion by its name, if the model has it. */
    void PlayNamed(const char* Name, float BlendSeconds);
    void StandAfterTalk(void);
    void MoveLips(void);

    OwnEffects m_OwnEffects;            // +0x288
    CActor::Handle m_TalkPartner;       // +0x153A0, whom they look at instead of the player
    bool m_bKeepsMotionInTalks = false;

    static constexpr float kRadius = 0.5f;         // +0x15B20
    static constexpr float kFollowDistance = 5.0f; // +0x15B00
    static constexpr int32_t kChannels = 3;
    static constexpr int32_t kNoArea = -1;
    static constexpr int32_t kOwnPlaces = 45;

    enum class JumpKind : int32_t
    {
        None = 0,
        Once = 1,
        Twice = 2,
    };

    void Change(State New);
    void Begin(State New);

    // ---- a fight: CActorPartnerFight.cpp

    /** @brief Whom they fight. 328: 0x140134470 (read), for a mode of their own only. */
    CActor* FindOpponent(void) const noexcept;
    void Fight(CActor& Whom, float Seconds);
    void StayInFight(const CActor& Whom);
    void Approach(const CActor& Whom);
    void Strike(const CActor& Whom);
    void AddBlowHits(void);
    void Watch(const CActor& Whom);
    void GoThrown(float Seconds);
    bool RagesNow(void) const noexcept { return m_FightMode == FightMode::Own && m_bMayUseMagic; }
    bool MayUseMagicOn(const CActor& Whom) const;
    bool TryMagic(const CActor& Whom);
    void GoOnWithMagic(const CActor& Whom);
    void TurnTo(const CActor& Whom) noexcept;
    float GetReachTo(const CActor& Whom) const noexcept;
    bool MayStrike(const CActor& Whom) const noexcept;
    float GetEvadeChance(const DamageInfo& Hit) noexcept;
    bool StepAside(void);
    bool HasRoom(const tp::K_MATH::CVector& Way) const;
    bool HoldGuard(const DamageInfo& Hit, DamageResult& Result);
    void Reel(const DamageInfo& Hit);
    bool HappensInSixtieth(float Percent) const noexcept;
    float GetMotionFrame(void) const noexcept;
    void SetPush(const tp::K_MATH::CVector& Way, float Rate) noexcept;
    void GoWithPush(float Frames) noexcept;

    void Stay(void);
    void Follow(void);
    void Jump(float Seconds);
    void Stroll(void);
    void GoAlongWall(float Seconds);
    void Roll(float Seconds);
    void ExecuteScript(float Seconds);
    void SeekForScript(void);
    void EndScriptPart(void);

    /** @brief Once in so many seconds, on the average. 0x14013D9B0 (read). */
    bool Happens(float Seconds) const noexcept;

    /** @brief Whether this frame has one of every so many sixtieths of a second. Retail counts frames, and has sixty in a second. */
    bool IsTurn(int32_t Sixtieths, uint32_t Shift = 0) const noexcept;

    bool TryToFollow(void);
    bool IsPlayerInArea(void) const;
    bool IsBetween(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To) const;
    bool IsWayToPlayerFree(void) const;
    std::optional<tp::K_MATH::CVector> FindFreeDirection(float Length) const;
    bool MayGo(const tp::K_MATH::CVector& Way);
    JumpKind FindJump(tp::K_MATH::CVector& Place) const;
    bool RollPast(const CollisionHit& Wall);
    bool RollTo(const tp::K_MATH::CVector& Place);
    float GetDistanceTo(const CActor& Other) const noexcept;
    bool MayAppear(void) const;
    void AppearAt(const tp::K_MATH::CVector& Place);
    void SlideAlongWalls(Touched& Told);
    void KeepOffWalls(Touched& Told);
    void KeepToFloor(Touched& Told, float Seconds);
    void CheckProgress(void);
    void WatchPlayer(float Seconds);

    void Play(Move Which, bool Loops, float BlendSeconds);
    void Play(int32_t Motion, bool Loops, float BlendSeconds, float Speed = 1.0f, float Frame = 0.0f);
    void PlayNext(Move Which, bool Loops, float BlendSeconds) { m_Next = { Which, Loops, BlendSeconds }; }
    void GoWith(Move Which);
    bool IsMotionFree(void) const noexcept;
    bool HasMotionEnded(void) const noexcept;
    tp::K_MATH::CVector GetMotionWay(void) const noexcept;
    float GetMotionTurn(void) const noexcept;
    void TurnTowards(const tp::K_MATH::CVector& Direction);

    const snow::ActorPlayable* GetPlayer(void) const noexcept;

    struct NextMotion
    {
        Move m_Which;
        bool m_bLoops;
        float m_BlendSeconds;
    };

    static bool s_bHeedsComputerWalls;

    static constexpr size_t kSpansOfBlow = 3; // of frames in which it hits

    FightMode m_FightMode = FightMode::WithPlayer;
    int32_t m_Blow = 0;                             // +0x15CA0
    int32_t m_LastBlow = 0;                         // +0x15CA4
    std::array<uint32_t, kSpansOfBlow> m_BlowIds{}; // +0x15CA8, DamageInfo::m_Blow
    float m_BlowPause = 0.0f;                       // +0x15EC4, seconds
    float m_LeapPause = 0.0f;                       // +0x15EE4
    float m_ApproachPause = 0.0f;                   // +0x15ED0, before magic
    bool m_bHasShot = false;                        // in this one
    int32_t m_MagicHits = 0;                        // +0x15EDC, since the last one that they stepped aside from
    bool m_bHasEvadedLate = false;                  // +0x15EE0
    bool m_bIsBlown = false;                        // +0x15CB8, slot 16
    tp::K_MATH::CVector m_BlownWay;                 // +0x15E80 and +0x15E90, metres in a sixtieth of a second
    tp::K_MATH::CVector m_Push;                     // +0x240, the same
    float m_PushRate = 0.0f;                        // how much less in each

    State m_State = State::Stay; // +0x15108
    float m_StateTime = 0.0f;    // +0x15110
    tp::mot::CDampRad m_Yaw;     // +0x15128
    float m_FrameSeconds = 0.0f;
    float m_Sixtieths = 0.0f; // retail asks the game's clock: 0x144B1D358

    int32_t m_Area = kNoArea;                               // +0x15160 and +0x15168
    snow::ScriptAction m_Action;                            // +0x151C8 and +0x151D0
    bool m_bIsInWay = true;                                 // +0x15B0D
    bool m_bIsAlwaysInWay = false;                          // +0x15B0E
    bool m_bMayAttack = true;
    bool m_bMayUseMagic = true;
    bool m_bNeverLeavesArea = false;
    bool m_bMayWarp = true;
    float m_ActionTime = 0.0f;                              // +0x15280
    bool m_bIsActionDone = false;                           // +0x15200
    HeadLook m_HeadLook;                                    // +0x15290
    Handle m_Player;                                        // +0x153A8
    WayTrail m_Trail;                                       // +0x153B0
    CRingBuff<tp::K_MATH::CVector, kOwnPlaces> m_OwnPlaces; // +0x15800, every fourth frame while they follow

    std::optional<Move> m_Move; // +0x8CC0, none for a motion of a script
    bool m_bLoops = false;
    std::optional<NextMotion> m_Next; // +0x8CE4
    std::optional<Move> m_HeldMove;   // ours: how they went when a script held everybody

    bool m_bIsAway = false;           // +0x15C41: has walked off a little
    bool m_bMayJump = true;           // +0x15EC8
    tp::K_MATH::CVector m_JumpFrom;   // +0x15C50
    tp::K_MATH::CVector m_JumpTo;     // +0x15C60
    bool m_bFliesThere = false;       // +0x15C72
    int32_t m_JumpsLeft = 0;          // +0x15CB4
    tp::K_MATH::CVector m_WantedWay;  // +0x15CC0, of this frame, before the walls
    float m_JumpPause = 0.0f;         // +0x15CD0
    bool m_bIsOnSomebody = false;     // +0x15F98
    float m_OnSomebodySeconds = 0.0f; // +0x15F9C
    float m_RollSpeed = 0.0f;         // +0x15C88, metres in a sixtieth of a second
    bool m_bWallIsRight = false;      // +0x15CBC
    float m_WallSeconds = -1.0f;      // 0x141101B50, one for all in retail
    float m_SecondsWithoutWay = 0.0f; // 0x142CA6DE0, too: there in frames
};

/** @brief Class name from RTTI (vtable 0x140AE9358). In retail there is one for the whole game, at 0x142C90E40. */
class CActorKaine final : public CActorPartner
{
protected:
    const char* GetMotionName(Move Which) const noexcept override;
    const char* GetTalkMotion(void) const noexcept override { return "kaine010_talk"; }          // 0x14013CEC0
    const char* GetMotionAfterTalk(void) const noexcept override { return "kaine010_idle_f"; } // 0x14013CED0
    bool IsTalkingStill(void) const noexcept override { return TalkGestures::AreForbidden(TalkGestures::Who::Kaine); }
};
