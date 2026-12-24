#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>

#include "game/ActorState.h"
#include "game/CActorBodyBase.h"
#include "game/CParamSetForVehicle.h"
#include "game/CollisionWorld.h"
#include "game/EnemyParam.h"
#include "game/HeadLook.h"
#include "game/ScriptAction.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "tagscript/TagScriptMachine.h"

/**
 * @brief Who lives by a program of their own: animals and bosses. The program says what they do, and calls the game's functions by numbers
 * to do it (CActorHasScriptNatives.cpp and the two files beside it). Class name from RTTI (its functions at 0x140AE1E28), as is that of the
 * machine below it. Between it and CActorBodyBase retail has one more class, whose fields are in here (0x140130480, read).
 *
 * Built so far is what sheep, dogs, pigs, lizards, mice and cats need. A number that is missing is logged, does nothing and answers 0.
 */
class CActorHasScript : public CActorBodyBase, private TagScriptMachine
{
public:
    /** @brief The name of the file with the program of a model, in lower case. */
    static std::string GetProgramFile(std::string_view Name);

    /**
     * @param StackSize how many values the program's stack holds
     * @param StackStart where those of its main function begin
     * 0x14010EC60 (read)
     */
    CActorHasScript(int32_t ChannelCount, size_t StackSize, int32_t StackStart);

    /**
     * @brief What it is worth, and with that what it is to the others: 0x140130480 (read). Before its program begins.
     * @param New its row in the tables
     */
    void SetNumbers(const EnemyParam& New) noexcept;

    /** @brief Its program begins, and with that its life. 0x140116730 and 0x140115280 (read). @param Name which one of the file */
    bool OpenScript(tp::fnd::SharedHandle<tp::res::ResourcePack> File, std::string_view Name);

    /** @brief Its motions by their numbers, as the programs know them: what follows the model's name in each. ActorKind::m_Motions. */
    void SetMotionNames(std::span<const std::string_view> Names) noexcept { m_MotionNames = Names; }

    /** @brief The area of the map's table that it does not leave for long; below 0 it may go anywhere. +0x14BF0. */
    void SetMoveArea(int32_t Area) noexcept { m_MoveArea = Area; }

    /** @brief 0x140114980 (read): the program hears of it, and does it if it can. */
    void DoForScript(const snow::ScriptAction& Action);

    /** @brief 180: 0x140112740 (read), but for the scenes in which others move it. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 181: 0x140113F30 (read), but for the three numbers that it knows itself. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Details) override;

    // What it is to the others and to the level.

    /** @brief 43 and 47: 0x140102E40 and 0x140102DC0 (read). */
    bool IsSolid(void) const noexcept override { return m_bIsSolid; }
    bool KeepsOthersOut(void) const noexcept override { return m_bKeepsOthersOut; }

    /** @brief 12: 0x140102D50 (read). Who does not look out goes through everything. */
    bool CollidesWithLevel(void) const noexcept override { return m_bLooksOut; }

    /** @brief 105: 0x140102E00 (read). */
    bool IsFlying_maybe(void) const noexcept override { return m_State.m_bFlies; }

    /** @brief 82: 0x1401021F0 (read). */
    int32_t GetHitBallCount(void) const noexcept override { return m_bHasBalls ? CActorBodyBase::GetHitBallCount() : 0; }

    /** @brief 18: 0x140102DB0 (read): walls do not shield it from hits, unless its program wants them to. */
    bool IsShieldedByWalls(void) const noexcept override { return false; }

    /** @brief 299: what a gauge shows. As CActorVehicle's. */
    float GetLifeShare(void) const noexcept override;

    /** @brief 236: always. */
    bool CanDissolve(void) const noexcept override { return true; }

    // For the frame.
    bool ExecuteSecond(float Seconds) override;
    bool ExecuteThird(float Seconds) override;
    void Draw(void) override;

    /** @brief 167, 173: 0x140111DE0 and 0x140111590 (read). Its program can hear of 168 and 169, too, in other words. */
    void OnTouch(CActor& Other) override;
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief 183, 319: 0x1401112A0 (read): its program ends. */
    void OnRemove(void) override;

    /** @brief What it does and how it moves, for the log and for tests. */
    std::string_view GetProgramState(void) const noexcept { return GetRunningName(); }
    const actor_state::State& GetState(void) const noexcept { return m_State; }

protected:
    /** @brief 55: whether its body is what it leaves, to be used by the player. 0x14005E910 (read) says no. */
    virtual bool IsLeftWithItems(void) const noexcept { return false; }

    void AdjustPose(float Seconds) override;

    /** @brief 171: 0x140113160 (read), but for the marks of the finishing blows and what makes a hit smaller by its ball (313, 314). */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief 174: 0x1401317E0 (read). */
    void OnDeath(void) override;

    /** @brief 165 and 166: 0x140111D20 and 0x1401125A0 (read). */
    void OnLanding(const CollisionHit& Floor) override;
    void OnWall(const CollisionHit& Wall) override;

    /** @brief 176: 0x14010E690 (read): the same as its death. */
    void OnDeadlyFall(void) override { OnDeath(); }

private:
    /** @brief The functions of the program that hear of something. It may exchange them. +0x15658 and +0x16310 to +0x16334. */
    enum class Event : size_t
    {
        Draw,              // each frame
        Message,           // OnMessage
        PreReceiveDamage,  // OnPreReceiveDamage
        ReceiveDamage,     // OnReceiveDamage
        HitGround,         // OnHitGround
        HitWall,           // OnHitWall
        HitObject,         // OnHitObject
        HitObjectInRange,  // OnHitObjectCheckRange
        HitAttack,         // OnHitAttack: a blow of its own has met somebody
        ScriptMode,        // OnScriptEventMode
        Count,
    };

    /** @brief How it stands on what is below it: +0x15520, 0x140130CD0 (read). */
    enum class Stance : int32_t
    {
        AsItIs = 0,
        Upright = 1,
        OnSurface = 2,  // on walls and ceilings, too
        AlongFloor = 3, // up and down with the ground, but never to the side
        OnBone = 4,
    };

    using Values = std::span<const tagscript::Value>;

    /** @brief The machine calls a function of the game. 0x1401277A0 for -102 to 153, 0x14011A440 for 154 to 483 (read). */
    bool CallNative(uint32_t Number, Values Arguments) override;

    // Each of them answers whether the number is one of its own.
    bool CallProgramNative(int32_t Number, Values Arguments, bool& LetsGo);
    bool CallPlaceNative(int32_t Number, Values Arguments);
    bool CallCollisionNative(int32_t Number, Values Arguments);
    bool CallMotionNative(int32_t Number, Values Arguments);
    bool CallActorNative(int32_t Number, Values Arguments);
    bool CallTargetNative(int32_t Number, Values Arguments);
    bool CallHitNative(int32_t Number, Values Arguments);
    bool CallNeckNative(int32_t Number, Values Arguments);

    // What the native functions do.
    void SetLife(int32_t Life) noexcept;
    void SetEvent(Event Which, const tagscript::Value& Name);
    void ChangeState(Values Arguments);
    void ChangeMovement(Values Arguments, bool Now);
    void PlayMotion(Values Arguments);
    void AddActionTarget(Values Arguments);
    float GetMovementValue(std::string_view Name) const;
    void MakeHit(Values Arguments) const;
    void MakeEffect(Values Arguments) const;
    void StainGround(Values Arguments) const;
    void TellGroup(Values Arguments);
    void ChooseTarget(int32_t Who, bool ByScriptNumber);

    /** @brief A function of the program hears of something; no more values than it asks for. @return its answer */
    tagscript::Value Tell(Event Which, Values Told);
    bool Hears(Event Which) const noexcept { return m_Events[static_cast<size_t>(Which)] != tagscript::Program::kNotFound; }

    int32_t FindFunction(const tagscript::Value& Name) const noexcept { return GetProgram().FindFunction(GetText(Name)); }
    std::string_view GetText(const tagscript::Value& Offset) const noexcept;

    // Motions.
    std::string_view GetMotionName(int32_t Number) const noexcept
    {
        return Number >= 0 && static_cast<size_t>(Number) < m_MotionNames.size() ? m_MotionNames[static_cast<size_t>(Number)]
                                                                                 : std::string_view();
    }

    int32_t FindMotion(int32_t Number) const;
    int32_t GetFrameCount(int32_t Motion) const;
    float GetFrame(int32_t Channel) const noexcept;
    float GetStartFrame(int32_t Motion, float Wanted, float Speed) const;
    bool Play(int32_t Channel, int32_t Motion, bool Loops, tp::mot::MotionOrder::Start Start, float BlendSeconds, float Speed, float Frame);

    // The frame.
    void EnterState(void);
    void ExecuteState(float Seconds);
    void MoveByMotion(void);
    void LieDead(void);
    void BeginFall(void);
    void StandOnGround(float Seconds);
    void LookOut(float Seconds);
    bool LooksForFloorAhead(float Seconds) const;
    void LookForTarget(void);
    bool IsTurn(uint32_t Offset) const noexcept;
    bool IsInPicture(void) const noexcept;
    void TellAboutLevel(Event Which, const CollisionHit& Hit);

    CActor* FindTarget(void) const noexcept { return Find(m_Target); }
    bool IsInMoveArea(const tp::K_MATH::CVector& Position) const;

    /** @brief The player or who strikes for them 0, the partners 1 and 2, everybody else 3. 0x140115CA0 (read). */
    static int32_t GetWho(const CActor* pActor) noexcept;

    /** @brief A direction in its own axes, as an angle: how far to the left, and how far down. 0x1401157E0 and 0x140115700 (read). */
    float GetYawTo(const tp::K_MATH::CVector& Direction) const noexcept;
    float GetPitchTo(const tp::K_MATH::CVector& Direction) const noexcept;

    static constexpr size_t kTimers = 16;
    static constexpr float kNoTimer = 10000.0f; // 0x140AE4F4C: also what they all begin with
    static constexpr size_t kBlowKinds = 4;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File;
    std::string m_ProgramName;
    std::span<const std::string_view> m_MotionNames; // lists of the program, which stay
    std::array<int32_t, static_cast<size_t>(Event::Count)> m_Events;

    actor_state::State m_State;                    // +0x143E0
    std::optional<actor_state::State> m_NextState; // the other one of the two there
    std::array<float, kTimers> m_Timers;           // +0x162BC, seconds

    EnemyParam m_Sheet = {};       // +0x14850
    CParamSetForVehicle m_Numbers; // +0x148F0
    int32_t m_MoveArea = -1;       // +0x14BF0
    Handle m_Target;               // +0x1EC, at first the player

    bool m_bIsSolid = true;        // +0x15682
    bool m_bKeepsOthersOut = true; // +0x15681
    bool m_bHasProgramEnded = false; // +0x16870
    bool m_bIsGone = false;          // ours: its program has removed it
    bool m_bHasBalls = true;         // +0x1552E

    // Ours: how those die whom the game lets nobody hurt, dogs, pigs and cats. Their programs do not know what to do then.
    bool m_bLiesDead = false;
    bool m_bHasFallen = false;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Lender; // the sheep, until they have its fall
    std::vector<uint8_t> m_LentFall;

    // What it looks out for, and what it has seen.
    float m_Frames = 0.0f;           // ours, for the turns: sixtieths of a second. Retail takes the game's counter of frames
    uint32_t m_NewFrames = 0;        // how many of them have begun in this frame
    bool m_bLooksOut = true;         // +0x14840
    bool m_bHasFloorAhead = true;    // +0x15810
    float m_FloorAheadAngle = 0.0f;  // +0x15814, radians
    float m_FloorAheadDistance = 0.01f; // +0x15818
    float m_FloorAheadHeight = 0.01f;   // +0x1581C
    bool m_bSeesTarget = false;         // +0x167AC
    float m_UnseenSeconds = 1000.0f;    // +0x167B0

    Stance m_Stance = Stance::Upright;                // +0x15520
    float m_SurfaceOffset = 0.5f;                     // +0x1554C, metres over what it stands on
    float m_SteepestPitch = std::numbers::pi_v<float>; // +0x1555C
    float m_DeadSeconds = 0.0f;                       // +0x15538
    int32_t m_LastMotion = -1;                        // +0x8CC0
    float m_Height_maybe = 1.0f;                      // +0x15550

    std::array<uint32_t, kBlowKinds> m_Blows = {};    // +0x15800
    tp::K_MATH::CVector m_HitAngles;                  // +0x15820, of the last hit that it took
    float m_HitBloodSize = 1.0f;                      // +0x15830
    size_t m_HitBloodSet = 0;                         // +0x15834

    HeadLook m_Neck;         // +0x156A0
    int32_t m_NeckBone = -1; // +0x157B0
    int32_t m_NeckAxis = 0;  // +0x157B4
    std::function<void(void)> m_OnScriptDone; // +0x167E8
    std::set<int32_t> m_MissingNatives;
};
