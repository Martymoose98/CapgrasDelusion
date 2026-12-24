#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game/ActionCamera.h"
#include "game/ActionDamage.h"
#include "game/ActorActionModel.h"
#include "game/CameraLook.h"
#include "game/HitBlood.h"
#include "game/HitStatus.h"
#include "game/PlayerInput.h"
#include "game/PlayerSpec.h"
#include "game/StateActionBase.h"
#include "game/StateActionGlobal.h"
#include "game/StateActionTurn.h"
#include "libtp/mot/Damping.h"

class ActorCrowd;

namespace snow
{

class player_neck_controller;

/** @brief What a factor is for. Retail's numbers, by the functions that ask for them (0x140670A40, read). */
enum class Rate : uint8_t
{
    Time = 4, // of its own way and turn
    TopSpeed = 5,
    Acceleration = 6,
    Braking = 7,
    Stick = 8,
    TurnSpeed = 9,
    TurnAcceleration = 10,
    TurnBraking = 11,
    Gravity = 12,
    Push = 13, // of the ways that others and actions add
    JumpSpeed = 14,
};

/** @brief What the body turns to: retail's numbers, +0x15FF8. */
enum class BodyTurn : uint8_t
{
    ByMovement = 0,
    Stays = 1, // unless somebody gives it a direction (+0x15FFC), which nothing that is built does
    WithCamera = 2,
};

/** @brief What the blows of somebody are worth before the action's own numbers. 357 to 360. */
struct AttackStrength
{
    int32_t m_Life = 0;
    int32_t m_Endurance = 0;
    int32_t m_Guard = 0;
    int32_t m_LeastEndurance = 0;
    uint32_t m_Flags = 0; // DamageFlag
};

/**
 * @brief An actor that acts and moves by itself: its speed follows the stick, it turns to where it goes, jumps, falls, and stays off walls
 * and on floors. Class name from RTTI (vtable 0x140C89000). The numbers come from a RunnerSpec. Not built: other actors in the way, and the
 * way another actor pushes it.
 */
class ActorActionBody : public ActorActionModel
{
public:
    ActorActionBody(void);

    /** @brief 369: 0x140674010 (read). The row has to stay. */
    void SetRunnerSpec(const RunnerSpec& Spec) noexcept;
    const RunnerSpec& GetRunnerSpec(void) const noexcept { return *m_pSpec; }

    ActionStateController& GetController(void) noexcept { return m_Controller; }
    const ActionStateController& GetController(void) const noexcept { return m_Controller; }

    /** @brief The stick as a direction in the world, up to 1 long, and the same with its factor. +0x15FC8 and +0x15FD4. */
    void SetStick(const tp::K_MATH::CVector& Direction) noexcept;
    const tp::K_MATH::CVector& GetStick(void) const noexcept { return m_Stick; }
    const tp::K_MATH::CVector& GetWeightedStick(void) const noexcept { return m_WeightedStick; }

    /** @brief The stick as a state holds it, whatever the action makes of its length. In 0x140590790 (read). */
    void ForceStick(const tp::K_MATH::CVector& Direction) noexcept;

    /** @brief The stick as an action wants it, instead of the player's. In 0x1406BCB40 (read). The command has to stay. */
    void SetForcedInput(const command::ForceInputDirection* pCommand) noexcept { m_pForcedInput = pCommand; }
    tp::K_MATH::CVector GetForcedStick(const tp::K_MATH::CVector& Stick) const noexcept;

    /**
     * @brief 424 and 425: a push that fades, 0x14066DEA0 and 0x140673EB0 (read).
     * @param Speed metres in a thirtieth of a second. @param Rate the share of it that goes in the same time.
     */
    void Push(const tp::K_MATH::CVector& Speed, float Rate, int32_t Group);
    void RemovePushes(int32_t Group) noexcept; // 422: 0x140670D10 (read)
    void RemoveAllPushes(void) noexcept { m_Pushes.clear(); } // the same with the group -1
    void PushByAction(const command::OuterPower& Command, const tp::K_MATH::CVector& Direction);

    /** @brief A direction by its angle to where the body looks. */
    tp::K_MATH::CVector GetDirectionAt(float Angle) const noexcept;

    /** @brief The waist of the one that it aims at. Nobody is, here: whoever fights says who. */
    virtual std::optional<tp::K_MATH::CVector> GetTargetPlace(void) const noexcept { return std::nullopt; }

    ActionCamera& GetActionCamera(void) noexcept { return m_ActionCamera; }
    GroundBloodWish& GetGroundBlood(void) noexcept { return m_GroundBlood; }

    /** @brief The same as the player holds it, before the camera turns it. +0x140 of the controller. */
    void SetRawStick(const StickInput& Stick) noexcept { m_RawStick = Stick; }
    const StickInput& GetRawStick(void) const noexcept { return m_RawStick; }

    /** @brief How it goes over the ground of itself, in metres a second. +0x5FDF4. */
    const tp::K_MATH::CVector& GetSpeedVector(void) const noexcept { return m_Speed; }
    void SetSpeedVector(const tp::K_MATH::CVector& Speed) noexcept { m_Speed = Speed; }

    /** @brief It has no speed over the ground any more: 0x140670CD0. Nor in the air, nor a direction: with 0x140670C90 and 0x140670C60 (read). */
    void StopMoving(void) noexcept { m_Speed = {}; }

    /** @brief As if it stood on something. +0x5FE0C. */
    void ClearAirTime(void) noexcept { m_AirTime = 0.0f; }

    /** @brief 12: +0x62C00. A state that leads the body along a wall itself switches the level off for it. */
    void SetCollidesWithLevel(bool Value) noexcept { m_bCollidesWithLevel = Value; }
    bool CollidesWithLevel(void) const noexcept override { return m_bCollidesWithLevel; }

    /** @brief 0x1406713B0 (read). */
    virtual bool IsOnLadder(void) const noexcept { return false; }

    void StandStill(void) noexcept;

    /**
     * @brief It turns, but neither the stick nor gravity moves it: +0x5FE19, for scripts. Of retail's two commands _PlayerMoveEnable sets it
     * and _PlayerMoveDisable takes it back, the wrong way round; the game's scripts use only the second.
     */
    void SetStaysInPlace(bool Value) noexcept { m_bStaysInPlace = Value; }

    /** @brief How fast it could come to a stand, in metres a second and second. 0x1406705F0 (read). */
    float GetBraking(void) const noexcept;

    /** @brief Another radius against walls than its spec's; below 0 for that one again. +0x62C34, 0x14066FD20 (read). */
    void SetOwnRadius(float Value) noexcept { m_OwnRadius = Value; }

    /** @brief Another factor of its speed and its motions, which no action changes: for scripts. */
    void SetLastingSpeedRate(float Value) noexcept;

    /** @brief 417 and 419: 0x14066FD60 and 0x140673920 (read), the angle about the axis that points up. */
    float GetYaw(void) const noexcept;
    void SetYaw(float Yaw) noexcept;

    /** @brief The state for the next frame. The one that is on stays until the end of this one. */
    void RequestState(std::unique_ptr<StateActionBase> pState) noexcept { m_pNextState = std::move(pState); }

    /** @brief Metres a second, up is positive. +0x1F4. */
    float GetRiseSpeed(void) const noexcept { return m_RiseSpeed; }
    void SetRiseSpeed(float Speed) noexcept { m_RiseSpeed = Speed; }

    /** @brief From an action: up so fast from now on, and for so many seconds nothing changes it. 0x140562550 (read). */
    void SetVerticalSpeed(float Speed, float Seconds, bool IsOnlyInAir) noexcept;

    /** @brief How long it has not stood on anything, how far down it has come in that time, and whether it has just landed. */
    float GetAirTime(void) const noexcept { return m_AirTime; }
    float GetFallDepth(void) const noexcept { return m_FallDepth; }

    /** @brief Whether a deep fall is another one than a jump, with a landing of its own. */
    virtual bool LandsHard(void) const noexcept { return true; }

    /** @brief Off: it goes through floors. _SetPlayerCheckFloorCollision, 0x1406FED50 (read). +0x62C04. */
    void SetFeelsFloors(bool Value) noexcept { m_bFeelsFloors = Value; }
    bool HasLanded(void) const noexcept { return m_bHasLanded; }

    /** @brief What the stick asks for: nothing, to walk or to run. 0x1406700B0 (read). */
    MoveKind GetMoveKind(bool Always) const noexcept;

    /** @brief The numbers for what it does, or null when it stands. 0x14066FAD0 (read). */
    const MoveStage* GetMoveStage(bool Always) const noexcept;

    /** @brief And those that change them in the air. 0x14066FA50 (read). */
    const AirStage& GetAirStage(void) const noexcept;

    /** @brief 374: 0x1406712B0 (read). */
    bool IsDashing(void) const noexcept { return m_Controller.m_Mode == MoveMode::Dash; }

    /** @brief After some time a dash is a fast one. 0x14069F400 (read). */
    bool IsFastDash(void) const noexcept;

    /** @brief 412: 0x140670800 (read). */
    const RunStage& GetDashStage(void) const noexcept { return IsFastDash() ? m_pSpec->m_FastDash : m_pSpec->m_Dash; }

    /** @brief 410, 411 and 413: 0x140670900, 0x140670890 and 0x140670850 (read), but for those who carry something. */
    virtual const MoveStage& GetWalkStage(void) const noexcept { return m_pSpec->m_Walk; }
    virtual const RunStage& GetRunStage(void) const noexcept { return m_pSpec->m_Run; }
    virtual const AirStage& GetJumpStage(void) const noexcept { return m_pSpec->m_Jump; }

    /** @brief 378: 0x140671310 (read). */
    bool IsTurningDash(void) const noexcept { return dynamic_cast<const StateActionDashTurn*>(m_pState.get()) != nullptr; }

    /** @brief 0x140671460 (read). */
    bool IsStickOutForDash(void) const noexcept;

    /** @brief The option of the settings menu: a run that goes on for some seconds becomes a dash. On in a new save (0x1411FE0EF). */
    void SetDashesByItself(bool Value) noexcept { m_bDashesByItself = Value; }
    virtual bool DashesByItself(void) const noexcept { return m_bDashesByItself; }

    /** @brief 380 and 381, whether it may walk and run; 383 and 384, whether it may jump, and once more in the air. */
    virtual bool CanMove(void) const noexcept { return true; }
    virtual bool CanRun(void) const noexcept { return true; }

    /** @brief 385: 0x1406B5FA0 (read), but for the scenes that do not allow it. */
    virtual bool CanDash(void) const noexcept { return CanRun(); }
    virtual bool CanJump(void) const noexcept;
    virtual bool CanJumpAgain(void) const noexcept;

    /** @brief 386: a second jump that is asked for now is kept until it may begin. 0x140671370 (read). */
    bool CanKeepJump(void) const noexcept;

    /** @brief 388: whether the button for jumping went down. */
    virtual bool IsJumpPressed(void) const noexcept { return false; }

    // 391 to 399: the names of the actions for what it does. An empty one stands for no action.
    virtual std::string GetStandAction(void) const { return {}; }
    virtual std::string GetWalkAction(int32_t /*Side*/, bool /*Begins*/) const { return {}; }
    virtual std::string GetRunAction(int32_t /*Side*/, bool /*Begins*/) const { return {}; }
    virtual std::string GetDashAction(int32_t /*Side*/, bool /*Begins*/) const { return {}; }
    virtual std::string GetBrakeAction(int32_t /*Side*/) const { return {}; }
    virtual std::string GetJumpAction(MoveKind /*From*/, bool /*Begins*/) const { return {}; }
    virtual std::string GetSecondJumpAction(MoveKind /*From*/) const { return {}; }
    virtual std::string GetFallAction(MoveKind /*From*/) const { return {}; }
    virtual std::string GetLandAction(MoveKind /*From*/, int32_t /*Side*/, bool /*GoesOn*/) const { return {}; }

    // Fighting.

    /** @brief What a hit may do to it now. */
    HitStatus& GetHitStatus(void) noexcept { return m_HitStatus; }

    /** @brief Whether a wall has stopped it in this frame. The first byte of +0x62BA0. */
    bool IsAtWall(void) const noexcept { return m_LastWall.m_bHit; }

    /** @brief What its action strikes with now. */
    ActionDamageList& GetHits(void) noexcept { return m_Hits; }

    virtual AttackStrength GetAttackStrength(void) const { return {}; }

    /** @brief How easily it swings its weapon, 0 to 9. */
    virtual size_t GetSwingLevel(void) const noexcept { return 0; }

    /** @brief Whether every blow is the first of a combo. A bit of +0x6B754. */
    virtual bool IsComboForbidden(void) const noexcept { return false; }

    /** @brief Whether a button that was pressed waits until it can be used. +0x300 of the controller. */
    virtual void KeepWishes(bool /*Value*/) noexcept {}

    /** @brief An action has a word for the magic that goes on: a RaiseFlag, with its number. 0x14053C590 (read). */
    virtual void TellMagic(uint8_t /*Flag*/, float /*Number*/) {}

    /** @brief The action of a magic begins: that is let go now; or is over, and then it does not wait any longer. In 0x140587580 and
     * 0x140587430 (read). */
    virtual void OnMagicAction(Wish /*Which*/, bool /*Begins*/) {}

    virtual void ForgetWishes(void) noexcept {}

    /** @brief A button as it is asked for: down, gone down in this frame, down for a while now, let go. */
    struct WishButton
    {
        bool m_bHeld = false;
        bool m_bPressed = false;
        bool m_bLong = false; // in the one frame in which it becomes that
        bool m_bReleased = false;
        float m_Frames = 0.0f;
    };

    /** @brief 502: all buttons that stand for a wish, as one. 0x1406BA9C0 (read). @param Always not what was kept, but this frame */
    virtual WishButton GetWishButton(Wish /*Which*/, bool /*Always*/ = false) const noexcept { return {}; }

    /** @brief Whoever it aims at now stays the one, or no longer. */
    virtual void KeepTarget(bool /*Value*/) noexcept {}

    /** @brief It aims at whoever has struck against its guard, until it is told null. */
    virtual void AimAtGuarded(const CActor* /*pWhom*/) noexcept {}

    /** @brief The hands of the book join, or strike: commands 119 and 120. */
    virtual void TellMagic(const command::JoinHands& /*How*/) {}
    virtual void TellMagic(const command::StrikeWithHand& /*How*/) {}

    /** @brief How fast the body turned in the last frame, radians a second, to the left above 0. +0x5FE04. */
    float GetTurnRate(void) const noexcept { return m_TurnRate; }

    /** @brief A flag that only the state understands. */
    void TellState(uint8_t Flag);

    /** @brief Whether nothing forbids it to guard. */
    virtual bool CanGuard(void) const noexcept { return true; }

    /** @brief The command's fields have to stay. */
    virtual void StartTargetTurn(const command::RotateToActionTarget& /*Turn*/) noexcept {}

    /** @brief Whether it is the one whom a blow would turn to. */
    virtual bool IsAimingAt(const CActor& /*Other*/) const noexcept { return false; }

    /** @brief What the state that is on was asked for by. 466: 0x1406BB530 (read). */
    Wish GetCurrentWish(void) const noexcept { return m_pState->GetWish(); }

    /** @brief Whether it moves about and does nothing else. */
    bool IsJustMoving(void) const noexcept;

    // For the commands.

    /** @brief Who it is of the five that can be played, and what it has in its hand: 0 nothing, 1 to 3 the kinds of weapons. */
    virtual uint8_t GetPlayerNumber(void) const noexcept { return 0; }
    virtual uint8_t GetWeaponInHand(void) const noexcept { return 0; }

    /** @brief While a script leads it, ScriptAction::m_SpeedMode; otherwise nothing. */
    virtual std::optional<int32_t> GetScriptSpeedMode(void) const noexcept { return std::nullopt; }

    /** @brief The kind of the weapon that is chosen, in the hand or not: a WeaponKind. */
    virtual uint8_t GetWeaponKind(void) const noexcept { return 0; }

    virtual void SetWeaponInHand(bool /*Value*/) noexcept {}
    virtual void MoveWeapon(float /*Seconds*/) noexcept {}
    virtual bool MayDraw(void) const noexcept { return true; }

    /** @brief During this action the weapon hangs on other bones; an empty name stands for the place of the actor. */
    virtual void SetWeaponBones(const char* /*InHand*/, const char* /*Away*/) {}

    /** @brief Whether it keeps an eye on somebody, whom the player has chosen. 0x1406BFB40 (read). Not built: whom. */
    virtual bool IsLockedOn(void) const noexcept { return false; }

    /** @brief Tells the script of the map what the player has done: jumped, struck, dodged. The numbers are the scripts' own. */
    virtual void TellScripts(int32_t Message) const;

    /** @brief Whom, for the camera; and the camera's word that it is over, when it cannot keep an eye on them any more. */
    virtual std::optional<LookTarget> GetLockedTarget(void) const noexcept { return {}; }
    virtual void Unlock(void) noexcept {}

    /** @brief What turns its head, or null. */
    virtual player_neck_controller* GetNeck(void) noexcept { return nullptr; }

    /** @brief The action draws the weapon or puts it away: if it is cut short, that is done at once. 0x1405542B0 (read). */
    void SetWeaponAfterAction(const std::optional<bool>& InHand) noexcept { m_WeaponAfterAction = InHand; }

    /** @brief The part of a factor that belongs to the action. 0x140676460 (read). */
    void SetRate(Rate Which, float Value) noexcept { m_Rates[static_cast<size_t>(Which)] = Value; }

    /** @brief A part that is 1 again at the beginning of the next frame (0x140672AF0). */
    void SetRateForFrame(Rate Which, float Value) noexcept { m_FrameRates[static_cast<size_t>(Which)] = Value; }

    /** @brief The part of the state, which gives it back itself. 437 to 439: 0x140673C40, 0x140673FC0 and 0x140673C10 (read). */
    void SetRateOfState(Rate Which, float Value) noexcept { m_StateRates[static_cast<size_t>(Which)] = Value; }

    float GetRate(Rate Which) const noexcept
    {
        const auto Index = static_cast<size_t>(Which);

        return m_Rates[Index] * m_FrameRates[Index] * m_StateRates[Index];
    }

    void SetBrakesAtOnce(bool Value) noexcept { m_bBrakesAtOnce = Value; }

    /** @brief Until the action is over. With the camera only in a map that is seen as usual. */
    void SetBodyTurn(BodyTurn Value) noexcept { m_BodyTurn = Value != BodyTurn::WithCamera || HasUsualView() ? Value : m_BodyTurn; }

    /** @brief Whether the map is seen from behind the player, and not from the side or from above. 0x1406BBF10 (read). */
    virtual bool HasUsualView(void) const noexcept { return true; }

    /** @brief The walk of the state that is on, if that has one of its own. */
    GuardWalk* GetGuardWalk(void) const noexcept { return m_pState != nullptr ? m_pState->GetGuardWalk() : nullptr; }

    void SetGroundDirection(SpeedDirection Value) noexcept { m_GroundDirection = Value; }
    void SetAirDirection(SpeedDirection Value) noexcept { m_AirDirection = Value; }

    /**
     * @brief Who plays the motions while the state's action goes on, and what stands in front of the names of the mode's actions. For
     * that retail has two lists at work, one of the state and one of the mode, each with motions on a layer of its own; here the mode's
     * takes the place of the state's, whose settings stay. In 0x14067CFD0 (read).
     */
    void SetModeActions(const char* Prefix, BodyUse Body, bool GoesOn);

    /** @brief Plays an action of the mode, with the prefix if there is one like that. Slot 400, 0x140670240 (read). */
    bool PlayModeAction(const std::string& Name);

    /**
     * @brief Whether the state's own action goes on. While one of the mode's has taken its place it does: retail has a list for each, and
     * the state's waits there for good.
     */
    bool IsStateActionPlaying(void) const noexcept { return m_bModeHasTakenOver || IsActionPlaying(); }

    /** @brief The name that this plays. */
    std::string GetModeAction(const std::string& Name) const;

    /** @brief Until the action is over. */
    void SetMayJump(bool Value) noexcept;
    void SetMoveSetting(MoveSetting Value) noexcept;

    /** @brief Whether it leans into its turns, and how it stops doing so: 0x140673560 (read). */
    void SetMayLean(bool Value) noexcept { m_bMayLean = Value; }
    void StandUpright(bool AtOnce) noexcept;

    void OnActionStart(const char* Name) noexcept override;

    // One frame.

    /** @brief 307, then the motions. 0x140672AF0 (read). */
    void PrepareExecute(float Seconds) override;

    /** @brief 310, then the model. 0x140671680 (read) and 0x140668FA0. */
    void UpdateModel(float Seconds) override;

    /** @brief 324: 0x14066E9B0 (read). The model leans about the actor's feet. */
    tp::K_MATH::CMatrix GetModelPlace(void) const noexcept override;

    /** @brief 311: the state looks once more, or gives way to the next one. 0x140674690 (read). */
    void LastUpdate(float Seconds) override;

    /** @brief 13 and 14: 0x14066FDC0, 0x1401BB660 (read). */
    uint32_t GetWallGroups(void) const noexcept override;
    uint32_t GetCeilingGroups(void) const noexcept override;

    /** @brief 191 and 192: 0x14066FDE0, 0x1406706B0 (read). */
    tp::K_MATH::CVector GetWaist(void) const noexcept override;
    tp::K_MATH::CVector GetShin(void) const noexcept override;

    /** @brief Slides along others or stops at them, and pushes the lighter ones aside. The middle of 0x140671680 (read). */
    void GoRoundActors(float Seconds);
    bool SlideAlong(const ActorCrowd& Crowd) noexcept;

    /** @brief 462: takes the way of this frame against walls and ceilings, then floors. 0x14066BE20 (read). */
    bool CollideWithWalls(float Seconds);

    /** @brief 463: finds the floor for the way of this frame, and lands. 0x14066D0B0 (read). */
    bool CollideWithFloor(float Seconds);

    /** @brief A floor with a number is deadly, or the script of the map takes the player back from it. In 0x14066D0B0 (read). */
    void OnFloorWithNumber(const CollisionHit& Floor);

    // The way of a frame, each part on its own. The first three are 456 to 458.

    /** @brief 0x14066ED80 (read). */
    tp::K_MATH::CVector GetControlledWay(float Seconds) noexcept;

    /** @brief The speed over the ground grows or shrinks. 0x14066EE70 (read). */
    tp::K_MATH::CVector UpdateSpeed(float Seconds) noexcept;

    /** @brief Neither up nor down any more, and as if it had not fallen. 0x140670C60 (read). */
    void StopRise(void) noexcept;

    /** @brief The part of the way that goes up. 0x14066ECA0 (read). */
    float UpdateRise(float Seconds) noexcept;

    /** @brief 459: the angle that it turns in this frame, to where it goes. 0x14066E0A0 (read). */
    float UpdateTurn(float Seconds) noexcept;

protected:
    /** @brief 308: what it decides, and the way that follows from it. 0x140672B70 (read). */
    bool ExecuteThird(float Seconds) override;

    /** @brief 165: 0x1400E2590 is empty for a player (inferred). */
    void OnLanding(const CollisionHit& /*Floor*/) override {}

    /** @brief 448: what is asked of it beside moving; a new state may come of it. */
    virtual void DecideWishes(void) {}

    /** @brief 451: what comes back over time. */
    virtual void Recover(float /*Seconds*/) {}

    StateActionBase* GetState(void) const noexcept { return m_pState.get(); }
    StateActionBase* GetNextState(void) const noexcept { return m_pNextState.get(); }

    /** @brief The next state takes the place of the one that is on. 0x140599440 (read). */
    void ChangeState(void);

private:
    /** @brief An entry of the list at +0x5FE20: a CDampNo on its way to nothing. */
    struct PushEntry
    {
        tp::mot::CDampNo<tp::K_MATH::CVector> m_Speed;
        int32_t m_Group = 0;   // +0x40
        bool m_bFades = false; // +0x49, in every second step
    };

    /** @brief 432 and 453: 0x14066F480 and 0x140672C50 (read), but for the flag at +0x48, which nothing here sets. */
    void AddPushes(float Seconds) noexcept;

    /** @brief What the commands of the action, or of the state, have left behind goes. */
    void EndActionPushes(command::OuterPower::Scope Scope) noexcept;

    static constexpr size_t kRateCount = 15;

    /**
     * @brief Water, sand and chasms, on its way, under it and round its feet. The end of 0x14066BE20 with 0x14066B890 (read).
     */
    void LookForDeadlyGround(void);

    /** @brief 450: 0x1406742F0 (read). */
    void AddControlledWay(float Seconds) noexcept;

    /** @brief 0x140670700 (read). */
    float GetTurnSpeed(void) const noexcept;

    /** @brief 454: 0x1406735C0 (read). */
    void UpdateLean(float Seconds) noexcept;

    void StopAtWall(const CollisionHit& Wall, const tp::K_MATH::CVector& Direction, float Length, float Radius,
                    tp::K_MATH::CVector& Next) const noexcept;
    void CollideWithCeiling(tp::K_MATH::CVector& Next, float Radius) const noexcept;

    const RunnerSpec* m_pSpec = nullptr;                         // +0x62D70
    bool m_bFeelsFloors = true;
    ActionStateController m_Controller;                          // +0x15CB8
    StateActionGlobal m_GlobalState;                             // +0x161F8
    std::unique_ptr<StateActionBase> m_pState;                   // +0x16200, and the next one
    std::unique_ptr<StateActionBase> m_pNextState;               // +0x16208
    /** @brief What command::VerticalSpeed leaves behind for some frames. */
    struct HeldRise
    {
        float m_Speed = 0.0f;
        float m_Seconds = 0.0f;
        bool m_bOnlyInAir = false;
    };

    HeldRise m_HeldRise;
    std::array<float, kRateCount> m_Rates;                       // +0x601E0, there with twelve parts each: the one of the action,
    std::array<float, kRateCount> m_FrameRates;                  // those of a frame,
    std::array<float, kRateCount> m_StateRates;                  // and those of the state
    StickInput m_RawStick;                                       // +0x15DF8
    tp::K_MATH::CVector m_Stick;                                 // +0x15FC8
    tp::K_MATH::CVector m_WeightedStick;                         // +0x15FD4
    tp::K_MATH::CVector m_LastStick;                             // +0x5FDE8, its last direction
    tp::K_MATH::CVector m_Speed;                                 // +0x5FDF4
    SpeedDirection m_GroundDirection = SpeedDirection::ByFacing; // +0x5FDC2
    SpeedDirection m_AirDirection = SpeedDirection::OfStage;     // +0x5FDC3
    BodyTurn m_BodyTurn = BodyTurn::ByMovement;                  // +0x15FF8
    bool m_bStaysInPlace = false;                                // +0x5FE19
    bool m_bCollidesWithLevel = true;                            // +0x62C00
    float m_OwnRadius = -1.0f;                                   // +0x62C34
    float m_LastingSpeedRate = 1.0f;                             // +0x60300, the part of Rate::TopSpeed that scripts set
    bool m_bBrakesAtOnce = false;                                // +0x60780
    ActionDamageList m_Hits;                                     // +0x607B8
    std::optional<bool> m_WeaponAfterAction;                     // +0xC34 of the flags that the action has raised
    bool m_bActionForbidsJump = false;                           // +0xC54 of the executor: goes back when the action is over,
    bool m_bActionSetsMove = false;                              // and so does this
    std::string m_ModePrefix;                                    // of command::ModeActions, in retail with what the state's action keeps
    bool m_bPlaysMode = false;                                   // the action that begins now is the mode's
    bool m_bModeHasTakenOver = false;                            // and the one that goes on is, too, within a state
    bool m_bDashesByItself = false;                              // 0x1411FE0EF
    float m_TurnStep = 0.0f;                                     // +0x5FDE4, of this frame
    float m_TurnSpeed = 0.0f;                                    // +0x5FE00
    float m_TurnRate = 0.0f;                                     // +0x5FE04
    float m_AngleToGo = 0.0f;                                    // +0x5FE08
    float m_AirTime = 0.0f;                                      // +0x5FE0C
    float m_FallDepth = 0.0f;                                    // +0x5FE10
    float m_StuckTime = 0.0f;                                    // +0x5FE14
    bool m_bHasLanded = false;                                   // +0x5FE18
    bool m_bMayLean = true;                                      // +0x1606E, the other way round
    tp::mot::CDampNo<float> m_SideStep;                          // +0x62AD0, metres to the left
    tp::mot::CDampRad m_LeanTurn;                                // +0x62AF8, the turn that the lean sees
    tp::mot::CDampRad m_Lean;                                    // +0x62B48, radians about the axis ahead
    CollisionHit m_LastWall;                                     // +0x62BA0, in this frame
    HitStatus m_HitStatus;                                       // +0x6B708

    /** @brief What commands have left behind, until the action or the state is over. */
    const command::ForceInputDirection* m_pForcedInput = nullptr;
    std::vector<PushEntry> m_Pushes;
    bool m_bEndsPushes[2] = {}; // with the action, with the state
    ActionCamera m_ActionCamera;
    GroundBloodWish m_GroundBlood;
};

} // namespace snow
