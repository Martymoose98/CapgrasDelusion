#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "game/ActionMagicController.h"
#include "game/MagicMarker.h"
#include "game/ActorActionBody.h"
#include "game/AutoWalk.h"
#include "game/LerpParameter.h"
#include "game/PlayerCollar.h"
#include "game/PlayerNeckController.h"
#include "game/PlayerInput.h"
#include "game/PlayerRecovery.h"
#include "game/PlayerSpec.h"
#include "game/ScriptAction.h"
#include "game/TargetFinder.h"
#include "game/TargetTurn.h"

class CPlayerParam;
class WeaponMan;

namespace snow
{

class StateActionTalk;
struct PlayerSeed;
enum class Reeling : int32_t;

/** @brief Retail's bits for what the player may not do. The names are ours. */
enum Forbidden : uint32_t
{
    Forbidden_Move = 0x1,
    Forbidden_Jump = 0x2,
    Forbidden_Attack = 0x4,
    Forbidden_Magic = 0x8,
    Forbidden_Guard = 0x20,
    Forbidden_Dodge = 0x40,
    Forbidden_Special_maybe = 0x80, // doors
    Forbidden_Ladder = 0x100,
    Forbidden_Combo = 0x200, // each blow is the first
    Forbidden_Charge = 0x400, // nothing asks for it yet
    Forbidden_Heavy = 0x800,
    Forbidden_AttackInAir = 0x1000,
    Forbidden_Run = 0x2000,
    Forbidden_Dash = 0x4000,
    Forbidden_SecondJump = 0x8000,
};

/** @brief Where a script lets the player be, +0x6B778: it chooses the motions, and in a room nobody fights. The names are ours. */
enum class ActionMode : int32_t
{
    Field = 0,
    Room = 1,  // its actions begin with "rm"
    Other = 2, // and here with "ms": slower ones; which place it is for was not seen
};

/** @brief What happens before a reserved ActorPlayable::ResetStatus. Retail's numbers, +0x6BA48. */
enum class StatusReserve : int32_t
{
    None = 0,
    GoesOn = 1,
    NoWayInAir = 2, // in the air it falls straight down
    NoWay = 3,
};

/**
 * @brief The actor that is played: Nier at any age, or Kaine. Class name from RTTI (vtable 0x140C92E68, 507 functions). Built so far: it
 * stands, walks, runs, dashes, jumps and falls, by the stick and one button, carries a weapon and looks about, does what scripts say, and
 * goes under in deep water. Not built: feet that find the ground.
 */
class ActorPlayable final : public ActorActionBody
{
public:
    /** @brief 0x1406AE9C0 (read in parts). */
    ActorPlayable(void);

    /** @brief 499: what the seed says beside the model. 0x1406CC840 (read in parts). */
    void SetSeed(const PlayerSeed& Seed);

    /** @brief Whose weapons and numbers it has. Those of the player, unless somebody else is played for a while. Ours. */
    void SetBelongings(WeaponMan& Weapons, CPlayerParam& Numbers) noexcept;
    WeaponMan& GetWeapons(void) const noexcept { return *m_pWeapons; }

    /** @brief Ours: a program has its hands, and it goes along with whoever is played. Then camera, picture and clock are not its own. */
    void SetBuddy(bool Value) noexcept { m_bIsBuddy = Value; }
    bool IsBuddy(void) const noexcept { return m_bIsBuddy; }

    /** @brief A buddy does not break the rules that a script has for the player. */
    void TellScripts(int32_t Message) const override;

    /** @brief What the scripts have said about whoever is played holds for this one now. Ours. */
    void TakeRulesOf(const ActorPlayable& Other) noexcept;

    /** @brief 501: the devices as this frame sees them. 0x1406C9750 and 0x1406BCB40 (read), but for what scripts and menus hold back. */
    void SetInput(const PlayerInput& Input, float Seconds) noexcept;

    /** @brief 370: how it takes hits. 0x140673FF0 (read). The row has to stay. */
    void SetDamageSpec(const DamageSpec& Spec) noexcept { m_pDamageSpec = &Spec; }
    const DamageSpec* GetDamageSpec(void) const noexcept { return m_pDamageSpec; }

    /**
     * @brief 43 and 47: whether it goes round others, and they round it: 0x1406BE720 (read). In a room that is seen from the side it does
     * not while it is in the air.
     */
    bool IsSolid(void) const noexcept override
    {
        return m_bIsSolid && m_bIsInWay && CollidesWithLevel() && m_PassingSeconds <= 0.0f && !IsJumpingInSideRoom();
    }
    bool KeepsOthersOut(void) const noexcept override { return IsSolid(); }

    /** @brief 506: what its states say, 0x1406CC360 (read): at a door, on a ladder and the like it goes through others. */
    void SetSolid(bool Value) noexcept { m_bIsSolid = Value; }

    /** @brief 40: 0x1406CC2D0 (read). */
    void SetInWay(bool Value) noexcept override { m_bIsInWay = Value; }

    /** @brief _SetActionMode, 0x1406F40B0 (read). */
    void SetActionMode(ActionMode Mode) noexcept { m_ActionMode = Mode; }
    ActionMode GetActionMode(void) const noexcept { return m_ActionMode; }

    /** @brief _SetPlayerNeckRotateInScriptMode: +0x6D720 (read). */
    void SetTurnsNeckForScript(bool Value) noexcept { m_bTurnsNeckForScript = Value; }

    /** @brief _SetPlayerDisablePadShakeCommand: the actions do not shake the pad. +0x6B74A (read). */
    void SetKeepsPadStill(bool Value) noexcept { m_bKeepsPadStill = Value; }
    bool KeepsPadStill(void) const noexcept { return m_bKeepsPadStill; }

    /** @brief Whether the hands are at a block. The first part of 0x1406BB7A0 (read). */
    bool HoldsBox(void) const noexcept;

    /** @brief _PlayerSetFixMoveLR, 0x1406EFAC0 (read): outside of rooms, too, it goes only along a picture that is seen from the side. */
    void SetGoesAlongPicture(bool Value) noexcept { m_bGoesAlongPicture = Value; }

    /** @brief It walks by itself: along an angle in the world, radians, or to a place. 0x1406B37B0, 0x1406B3930 (read). */
    void StartAutoWalk(float Yaw, AutoWalk::Pace How, std::function<void(void)> OnDone);
    void StartAutoWalkTo(const tp::K_MATH::CVector& Goal, AutoWalk::Pace How, std::function<void(void)> OnDone);
    void StopAutoWalk(void) noexcept { m_AutoWalk.Stop(); }

    /** @brief For so long it goes through others. +0x6B94C. */
    void SetPassingSeconds(float Seconds) noexcept { m_PassingSeconds = Seconds; }

    /** @brief What the automatic battle of the easiest game leaves alone. Retail's bits, at +0x6B500; nothing asks for them yet. */
    enum AutoBattleBit : uint32_t
    {
        AutoBattleBit_Weapon = 1 << 0,
        AutoBattleBit_Magic = 1 << 1,
        AutoBattleBit_Guard = 1 << 2,
        AutoBattleBit_Dodge = 1 << 3,
        AutoBattleBit_Jump = 1 << 4,
        AutoBattleBit_LockOn = 1 << 5,
        AutoBattleBit_Item = 1 << 6,
        AutoBattleBit_All = (1 << 7) - 1,
    };

    void SetAutoBattleInhibited(uint32_t Bits) noexcept { m_AutoBattleInhibited = Bits; }
    uint32_t GetAutoBattleInhibited(void) const noexcept { return m_AutoBattleInhibited; }

    /** @brief The next hit throws it over, however weak it is. For a script. */
    void SetThrownByNextHit(bool Value) noexcept { m_bIsThrownByNextHit = Value; }

    /** @brief Has used a thing. 0x1406C9890 (read). @param Benefit what the thing does, a number of ItemUse's */
    void LightUpAfterItem(size_t Benefit);

    // The next two are in PlayerRewards.cpp.

    /** @brief What it gets for somebody beaten, and who hears of that. For message 3 in 0x1406C4E60 (read). */
    void TakeReward(const CActor& Beaten, bool ByFinisher);

    /** @brief 354: what is seen and heard of a new level. 0x140672720 (read). @param Level to be said instead of the player's own */
    void ShowLevelUp(std::optional<int32_t> Level);

    /** @brief _SetPlayerMpFullMode: no magic costs anything, as long as it is on. +0x6B780. */
    void SetMagicStaysFull(bool Value) noexcept { m_bMagicStaysFull = Value; }

    /** @brief Whom its blows are meant for. +0x64038. */
    TargetFinder& GetTargetFinder(void) noexcept { return m_Targets; }
    const TargetFinder& GetTargetFinder(void) const noexcept { return m_Targets; }

    bool IsLockedOn(void) const noexcept override { return m_Targets.IsLocked(); }
    std::optional<LookTarget> GetLockedTarget(void) const noexcept override;
    void Unlock(void) noexcept override { m_Targets.Unlock(); }
    bool IsAimingAt(const CActor& Other) const noexcept override;
    void KeepTarget(bool Value) noexcept override;
    void AimAtGuarded(const CActor* pWhom) noexcept override;

    /** @brief A mark that is near comes before others. 0x1406CC210 (read). */
    void AimAtMark(const CActor& Marks, int32_t Mark) noexcept { m_Targets.Remember(Marks, TargetFinder::Reason::Mark, Mark); }

    void StartTargetTurn(const command::RotateToActionTarget& Turn) noexcept override;

    /** @brief 70: enemies and what can be broken, and one more that is not known. 0x1400F88D0 (read). */
    uint32_t GetTargets(void) const noexcept override;

    /** @brief 0x1406BF930 (read). */
    bool IsHelpless(void) const noexcept override;

    /** @brief 0x1406BF720 (read). */
    bool IsStriking(void) const noexcept override;

    /** @brief 298: 0x140670F30 with 0x1406BF4F0 (read), but for the guard that the game's easy mode raises by itself. */
    bool IsGuarding(const tp::K_MATH::CVector& Way) const noexcept override;

    /** @brief 82 to 84: a ball at each of some bones, for 0x1406BBAE0, 0x1406BBB10 and 0x1406BBA50 (read). Not built: that an action has
     * others (DamageCollisionOverride, 0x14067AF80). */
    int32_t GetHitBallCount(void) const noexcept override;
    float GetHitBallRadius(int32_t Ball) const noexcept override;
    tp::K_MATH::CVector GetHitBallCenter(int32_t Ball) const noexcept override;

    /** @brief The places on it for weapons and more: those of its clothes, which go first, and the others. Part of 0x1406CCE20 (read). */
    void SetParts(const PlayerParts* pOfClothes, const PlayerParts* pCommon) noexcept;

    /** @brief One of the places in the world; its own for one that there is not. 194: 0x1406BB070 (read). */
    tp::K_MATH::CMatrix GetPartPlace(int32_t Number) const noexcept override;

    /** @brief Where its weapon is now, in the hand or on the back. 0x1406BBF20 (read). */
    tp::K_MATH::CMatrix GetWeaponPlace(void) const noexcept;

    /**
     * @brief Where it is on somebody who plays this player in a scene. A part of 0x14063D700, with 0x1406BC7E0 and 0x1406BC440 (read). Not
     * built: how it is moved for the clothes of the android (+0x64030).
     * @param GoesOver in the last cut, where it has to be as in the game
     */
    tp::K_MATH::CMatrix GetWeaponPlaceOn(const CActorModelBase& Other, bool IsInHand, bool GoesOver) const noexcept;
    tp::K_MATH::CVector GetSoundPlace(command::SoundSource Source) const noexcept override;

    /** @brief Takes the weapon in the hand or puts it away. +0x6BA51. */
    void SetWeaponInHand(bool Value) noexcept override { m_bHasWeaponInHand = Value; }
    bool HasWeaponInHand(void) const noexcept { return m_bHasWeaponInHand; }

    /** @brief 0x14067AE90 (read). */
    void SetWeaponBones(const char* InHand, const char* Away) override;

    /** @brief From where it is now the weapon goes to its other place within some seconds. 0x1406CDDD0 (read). */
    void MoveWeapon(float Seconds) noexcept override;

    /** @brief Whether the weapon is seen at all, and whether it may be drawn and put away by itself. +0x6BA52 and +0x6BBF2. */
    void SetWeaponShown(bool Value) noexcept { m_bShowsWeapon = Value; }
    bool IsWeaponShown(void) const noexcept { return m_bShowsWeapon; }
    void SetMayDraw(bool Value) noexcept { m_bMayDraw = Value; }
    bool MayDraw(void) const noexcept override { return m_bMayDraw && HasFreeHands(); }

    /**
     * @brief Whether the player is at ease, as in a village: _SetPlayerRelaxMode, 0x140700350 (read). +0x6B761. The book goes by it; how
     * the player stands and walks among people does not yet.
     */
    void SetRelaxed(bool Value) noexcept { m_bIsRelaxed = Value; }
    bool IsRelaxed(void) const noexcept { return m_bIsRelaxed; }

    /** @brief From where the map is seen, and what the player may do there: a script says so. +0x6B775. Only the book asks for it yet. */
    void SetShootingMode(uint8_t Value) noexcept { m_ShootingMode = Value; }
    uint8_t GetShootingMode(void) const noexcept { return m_ShootingMode; }
    bool HasUsualView(void) const noexcept override { return m_ShootingMode == 0; }

    /** @brief Off: however deep it falls, it lands as after a jump. _SetPlayerHighLandEnable, 0x1406FF720 (read). +0x6BA5A */
    void SetLandsHard(bool Value) noexcept { m_bLandsHard = Value; }
    bool LandsHard(void) const noexcept override { return m_bLandsHard; }
    bool ThrowsLampShadowAtFirst(void) const noexcept override { return true; }

    /** @brief Whether the book may look down with a shot: _SetDownAimVulcan, 0x1406F8BD0 (read). +0x6BA4D. */
    void SetLooksDownWithShots(bool Value) noexcept { m_bLooksDownWithShots = Value; }

    /** @brief Whether it does so here: never where the player acts as in a room. In 0x1406B4AF0 (read). */
    bool LooksDownWithShots(void) const noexcept { return m_bLooksDownWithShots && m_ActionMode != ActionMode::Room; }

    /** @brief 492: the strap at its back and its numbers go by the weapon now. 0x1406C2AC0 and 0x140623FB0 (read). */
    void OnWeaponChange(void);

    player_neck_controller* GetNeck(void) noexcept override { return &m_Neck; }

    /** @brief 180: in 0x1406C4E60 (read). */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief Whom it talks with, or null. */
    const CActor* GetTalkPartner(void) const noexcept;

    /** @brief Whether the head stays straight, for a script. +0x6BA58. */
    void SetProhibitsNeck(bool Value) noexcept { m_bProhibitsNeck = Value; }

    uint8_t GetWeaponInHand(void) const noexcept override;
    uint8_t GetWeaponKind(void) const noexcept override;

    /** @brief 357 to 360: 0x1406B4A20, 0x14066F630, 0x140670BD0 and 0x14066F640 (read). */
    AttackStrength GetAttackStrength(void) const override;
    size_t GetSwingLevel(void) const noexcept override;

    /** @brief 173: 0x1406C3650 (read in parts): the moment for which everything stands still. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief What is the same for all players; null for none. The file has to stay. */
    void SetCommonSpec(const PlayerCommonSpec* pSpec) noexcept { m_pCommon = pSpec; }
    const PlayerCommonSpec* GetCommonSpec(void) const noexcept { return m_pCommon; }

    /** @brief What its weapon, or magic of those who go along, changes about a hit; null for nothing. In 0x1400E34B0 (read). */
    const HitRates* GetHitRates(const CActor& Target, const DamageInfo& Hit) const noexcept;

    WishButton GetWishButton(Wish Which, bool Always = false) const noexcept override;
    bool IsComboForbidden(void) const noexcept override { return IsForbidden(Forbidden_Combo); }
    void KeepWishes(bool Value) noexcept override { m_bKeepsWishes = Value; }
    void ForgetWishes(void) noexcept override { m_KeptButtons = {}; }
    void TellMagic(uint8_t Flag, float Number) override { m_Magic.OnMessage(Flag, Number); }
    void TellMagic(const command::JoinHands& How) override { m_Magic.OnJoin(How); }
    void TellMagic(const command::StrikeWithHand& How) override { m_Magic.OnStrike(How); }
    void OnMagicAction(Wish Which, bool Begins) override { m_Magic.OnAction(Which, Begins); }
    const ActionMagicController& GetMagic(void) const noexcept { return m_Magic; }

    /** @brief Which magic was begun last, or none. +0x6B77C, 0x140567310 (read). */
    void SetLastMagic(Wish Which) noexcept { m_LastMagic = Which; }
    Wish GetLastMagic(void) const noexcept { return m_LastMagic; }
    MagicMarker& GetMagicMarker(void) noexcept { return m_MagicMarker; }

    /** @brief What a magic is called in the names of actions. 0x1412FB370 (read). */
    static const char* GetWordOfMagic(Wish Which) noexcept;

    /** @brief At the start of the story there are only quick blows, on both buttons. +0x6B774, _SetPlayerLimitMode. */
    void SetLimited(bool Value) noexcept { m_bIsLimited = Value; }

    /** @brief 467 and 468: whether it can do something now, if the action lets it in. 0x1406B67F0 (read), but for riding. */
    bool CanDo(Wish Which, bool Always = false) const noexcept;

    /** @brief 283: 0x14066DFF0 (read). */
    float GetWeaponEffectSize(void) const noexcept override;

    /** @brief 320: what the action before has asked of the book goes back, too. */
    void OnActionStart(const char* Name) noexcept override;

    void PrepareExecute(float Seconds) override;

    /** @brief 159: 0x1406C6F20 (read in parts). */
    void LastUpdate(float Seconds) override;

    bool IsJumpPressed(void) const noexcept override { return m_Hands.m_bJumpPressed; }
    uint8_t GetPlayerNumber(void) const noexcept override { return m_PlayerNumber; }

    // For scripts, talks and scenes.

    /**
     * @brief A script takes over and makes it do something; what it does last goes on until EndScriptMode. Asked for while it still looks
     * round, the next action waits until it has. 0x1406CC460 (read).
     */
    void DoForScript(ScriptAction Action);

    /** @brief The hands count again. _EndUniqueActorScriptMode, 0x1406E8BC0 (read at its command). */
    void EndScriptMode(void) noexcept;

    bool IsLedByScript(void) const noexcept { return m_ScriptAction.m_Kind != ScriptAction::Kind::None; }

    /** @brief For the next DoForScript, and only for that one: +0x6B910, +0x6B914 and +0x6B918. */
    void SetNextScriptSpeedMode(int32_t Mode) noexcept { m_NextSpeedMode = Mode; }
    void SetNextScriptArrival(ScriptAction::Arrival Arrival) noexcept { m_NextArrival = Arrival; }
    void SetNextScriptIgnored(float MetresOrDegrees) noexcept { m_NextIgnored = MetresOrDegrees; }

    /**
     * @brief Nothing of what it was doing goes on: it stands on the ground, for itself again. _SetPlayerDefaultStatus: slot 6, 0x1406CB320
     * (read), but for the parts of it that belong to fighting.
     */
    void ResetStatus(void) noexcept override;

    /**
     * @brief A scene of the story has the player, who does nothing else: 0x1406CBC10 (read), where a state of its own, StateActionCutScene,
     * stands for that.
     * @param ActsAlong in a scene along a path its actions go on, and the scene only begins them and says where it is; otherwise the scene
     * moves its model, too
     */
    void EnterScene(bool ActsAlong = false);

    void LeaveScene(void);

    /**
     * @brief The player stands there as somebody else did, who has played them in a scene. 0x14039BB10 and 465, 0x1406B7320 (read).
     * @param Motion what the other one was doing, and at which frame: standing about goes on from there.
     */
    void StandLike(const tp::K_MATH::CMatrix& Place, const std::string& Motion, float Frame);

    /**
     * @brief The same as soon as it stands there anyway; until then it is not allowed anything. What a script has made it do meanwhile goes
     * on. 0x1406CA8A0 and 0x1406C7920 (read).
     */
    void ReserveStatus(StatusReserve What) noexcept { m_Reserved = What; }
    bool IsStatusReserved(void) const noexcept { return m_Reserved != StatusReserve::None; }

    /** @brief Whether the devices count for the player: not while a script leads it or the game is paused. 0x1406BCB40 (read). */
    bool AreHandsFree(void) const noexcept;

    /** @brief What it may not do, a bit each of Forbidden: in this frame, or until a script allows it again (+0x6B754, +0x6B75C). */
    void Forbid(uint32_t Actions) noexcept { m_ForbiddenNow |= Actions; }
    void SetForbiddenByScript(uint32_t Actions, bool IsForbidden) noexcept;
    bool IsForbidden(uint32_t Actions) const noexcept { return (m_ForbiddenNow & Actions) != 0; }

    /** @brief _SetPlayerForceNoMove, 0x1406FF6B0: it stays where it is, whatever it does. +0x5FE1A; that its way is dropped is inferred. */
    void SetForcedToStay(bool Value) noexcept { m_bIsForcedToStay = Value; }

    // For StateActionLadder and StateActionOpenDoor.

    /**
     * @brief A state begins whose motions alone lead the body: nothing of moving and fighting goes on, and neither the stick nor gravity
     * counts. What 0x140595750 and 0x1405830D0 have in common (read).
     */
    void BeginSpecial(void);
    void EndSpecial(void) noexcept;

    /** @brief 505: 0x1406BE0F0 (read), but for fishing and the like, and for a second kind of state that it allows. */
    bool CanBeginSpecial(void) const noexcept;

    /**
     * @brief 71: what others hear of it: 0 nothing, 1 it goes, 2 it runs or is in the air, 3 it fights. 0x1406BAB60 (read), but for a
     * switch (+0x16108). As in retail a dash is no louder than a walk.
     */
    int32_t GetNoise(void) const noexcept;

    /** @brief Whether the button for doors and people does something: a part of 0x1406BE240 (read). */
    bool HasFreeHands(void) const noexcept { return GetState() == nullptr || !GetState()->HasHands(); }

    /** @brief What counts of the hands in this frame. */
    const PlayerInput& GetHands(void) const noexcept { return m_Hands; }

    /** @brief 0x14053AE90 (read). */
    void ClearMagic(void) { m_Magic.Clear(); }

    bool IsOnLadder(void) const noexcept override;

    /** @brief On a ladder, and not on the way off it: the book makes room then. 0x1406713E0 (read). */
    bool IsHeldByLadder(void) const noexcept;

    // For StateActionEvent.
    ScriptAction& GetScriptAction(void) noexcept { return m_ScriptAction; }
    bool TakeNextScriptAction(void);
    void FinishScriptAction(void);

    std::optional<int32_t> GetScriptSpeedMode(void) const noexcept override;

    // 380 to 385: 0x1406B6060, 0x1406B60A0, 0x1406B6040, 0x1406B5FF0 and 0x1406B5FA0 (read), but for riding.
    bool CanMove(void) const noexcept override { return !IsForbidden(Forbidden_Move); }
    bool CanRun(void) const noexcept override { return !IsForbidden(Forbidden_Run); }
    bool CanGuard(void) const noexcept override { return !IsForbidden(Forbidden_Guard); }
    bool CanDash(void) const noexcept override
    {
        return !IsForbidden(Forbidden_Dash) && m_ActionMode != ActionMode::Room && ActorActionBody::CanDash();
    }
    bool CanJump(void) const noexcept override { return !IsForbidden(Forbidden_Jump) && ActorActionBody::CanJump(); }
    bool CanJumpAgain(void) const noexcept override;

    /** @brief In 0x1406A3850 (read): only outside a run becomes a dash by itself. */
    bool DashesByItself(void) const noexcept override
    {
        return m_ActionMode == ActionMode::Field && ActorActionBody::DashesByItself();
    }

    /** @brief 410, 411 and 413: 0x1406BBCF0, 0x1406BBCD0 and 0x1406BBCA0 (read). */
    const MoveStage& GetWalkStage(void) const noexcept override;
    const RunStage& GetRunStage(void) const noexcept override;
    const AirStage& GetJumpStage(void) const noexcept override;

    void UpdateModel(float Seconds) override;

    // 391 to 399, for hands that carry nothing: 0x1406BA1A0, 0x1406BA780, 0x1406B9F80, 0x1406B9320, 0x1406BA3A0, 0x1406B99C0, 0x1406B9500,
    // 0x1406B9710 and 0x1406B9CB0 (read).
    std::string GetStandAction(void) const override;
    std::string GetWalkAction(int32_t Side, bool Begins) const override;
    std::string GetRunAction(int32_t Side, bool Begins) const override;
    std::string GetDashAction(int32_t Side, bool Begins) const override;
    std::string GetBrakeAction(int32_t Side) const override;
    std::string GetJumpAction(MoveKind From, bool Begins) const override;
    std::string GetSecondJumpAction(MoveKind From) const override;
    std::string GetFallAction(MoveKind From) const override;
    std::string GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const override;

protected:
    /** @brief 448: 0x1406CDEC0 (read), but for the finisher and changing the weapon. */
    void DecideWishes(void) override;

    /** @brief 0x1406742E0 (read), and what a script wants of it: in 0x1406C4430 (read). */
    void Recover(float Seconds) override;

    /** @brief 166: 0x1406C3F60 (read), but for other actors that are walls. */
    void OnWall(const CollisionHit& Wall) override;

    /** @brief 171: 0x1406C7B90 (read), but for the guard and for riding. In PlayerHits.cpp. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    bool ExecuteThird(float Seconds) override;

    /** @brief 59: 0x1406BB580, metres. */
    float GetDeadlyFall(void) const noexcept override;

    /** @brief 176 and 178: 0x1406CB040 and 0x1406CB0E0 with 0x1406CB9D0 (read). */
    void OnDeadlyFall(void) override;
    void OnDeadlyGround(const CollisionHit& Ground) override;

    /** @brief 156: 0x1406C96D0 (read in parts). */
    bool ExecuteSecond(float Seconds) override;

    /** @brief 255: 0x1406C0120 (read), but for the body that turns to where it goes, and the feet. */
    void AdjustPose(float Seconds) override;

private:
    void SetWeaponSounds(void);
    using ButtonStates = std::array<WishButton, static_cast<size_t>(FightButton::Count)>;

    /** @brief What a button stands for: 0x1406BA9C0 (read). */
    Wish GetWishOf(FightButton Button) const noexcept;

    /** @brief Whether the action lets it in now: 496 and 497 with the masks of ActionCancel. */
    bool IsAskedFor(Wish Which) const noexcept;

    bool DecideBlow(Wish Which);

    /** @brief Strikes, and nothing of the blow says yet that magic is free. 0x1406BFB00 (read). */
    bool IsInAttack(void) const noexcept;

    /** @brief One of the magics begins, or is let go. A part of 0x1406CDEC0 (read), but for what is said when there is no power for it. */
    /** @return whether it does something for one that is let go */
    bool DecideMagic(Wish Which);

    /** @brief The action with which a magic is let go, if there is one. In 0x1406CDEC0 (read). */
    bool LetMagicGo(Wish Which, AttackKey::Press How);

    // A hit, in PlayerHits.cpp.
    const DamageSpec::HitBall* FindHitBall(int32_t Ball) const noexcept;
    Reeling ChooseReeling(DamageInfo& Hit, uint32_t& Answers) const noexcept;
    void PlayGuardSounds(const DamageInfo& Hit);
    bool GuardsInTime(const DamageInfo& Hit, const CActor& Attacker) const noexcept;
    bool IsInFront(const tp::K_MATH::CVector& Way, float Width) const noexcept;
    void Bleed(const DamageInfo& Hit);
    void PushByHit(const DamageInfo& Hit);

    /** @brief The button that locks on to somebody, lets go again, or turns the camera behind the player. 0x1406B5B20 (read), but for going
     * from one to the next. */
    void UpdateLockOn(void) noexcept;
    void UpdateTargets(float Seconds);

    /** @brief Whether the player goes to a ladder: in 0x1406C6F20 (read), but for riding and for what is carried. */
    void LookForLadder(void);

    /** @brief 217: 0x1406B57C0 (read): by the way from the camera to the line between its feet and its eyes. */
    void FadeNearCamera(float Seconds) override;

    void DecideMoving(void);

    /** @brief The book says that there is not enough power for a magic. 0x1406CA720 (read), but for the picture as a whole. */
    void RefuseMagic(void);

    /** @brief Stands there and charges, if nothing else is asked for: at 0x1406CF346 in 0x1406CDEC0 (read). */
    bool PoseWithMagic(void);

    const PlayerPart* FindPart(int32_t Number) const noexcept;

    tp::K_MATH::CMatrix GetWeaponBase(void) const noexcept;

    bool IsJumpingInSideRoom(void) const noexcept;

    /** @brief The stick, turned by the camera. Seen from the side, only its way along the picture counts. In 0x1406BCB40 (read). */
    tp::K_MATH::CVector TurnStick(void) const noexcept;

    /** @brief Of the way of this frame only what goes along the picture is left. The second half of 0x1406C66D0 (read). */
    void GoAlongPicture(void) noexcept;

    /** @brief How the names of most actions begin, by the mode. */
    const char* GetModeName(void) const noexcept;

    /** @brief How the names of actions begin: of those that dash, and of those in the air. */
    std::string GetDash(void) const;

    void UpdateReserved(void);
    void TurnNeck(float Seconds);

    // For a talk, from the messages of those who talk.
    bool IsInScriptState(void) const noexcept;
    void RememberTalk(ScriptAction::Talk How, const CActor* pPartner) noexcept;
    void BeginTalk(CActor* pPartner);
    void TalkWith(CActor* pPartner, bool Speaks);
    void StopTalking(bool IsLastWord);
    void EndTalk(void) noexcept;
    StateActionTalk* FindTalk(void) const noexcept;

    /** @brief How the face looks as things are. */
    ActorFace::Look GetLook(void) const noexcept;
    std::string GetStart(MoveKind From, bool ByMode) const;

    WeaponMan* m_pWeapons;                       // ours, as are the next three
    CPlayerParam* m_pNumbers;
    int32_t m_KnownWeapon = -1;                  // for which OnWeaponChange was
    bool m_bIsBuddy = false;
    PlayerRecovery m_Recovery;                   // +0x60788
    ActionMagicController m_Magic{ *this };      // +0x67CA0
    MagicMarker m_MagicMarker;                   // +0x6DA20
    uint32_t m_AutoBattleInhibited = 0;          // +0x6B500, AutoBattleBit
    bool m_bMagicStaysFull = false;              // +0x6B780
    float m_RefusedSeconds = 0.0f;               // +0x6B714; retail has one for each button
    PlayerInput m_Input;                         // +0x15CE8 and on
    ButtonStates m_Buttons;                      // +0x15CD8
    bool m_bTurnsNeckForScript = false;
    bool m_bKeepsPadStill = false;
    ButtonStates m_KeptButtons;                  // +0x15E48
    bool m_bKeepsWishes = false;                 // +0x15FB8
    bool m_bIsLimited = false;                   // +0x6B774
    bool m_bIsThrownByNextHit = false;           // +0x6B749
    ActionMode m_ActionMode = ActionMode::Field; // +0x6B778
    bool m_bGoesAlongPicture = false;            // +0x6B760
    const PlayerCommonSpec* m_pCommon = nullptr; // +0x64008
    TargetFinder m_Targets;                      // +0x64038
    TargetTurn m_TargetTurn;
    float m_NoTargetSeconds = 0.0f; // +0x6B710
    bool m_bLockOnWaits = false; // +0x6E618, the button for it is down and may still become one for the camera
    PlayerInput m_Hands;                         // of these what counts in this frame
    ScriptAction m_ScriptAction;                 // +0x6B784
    AutoWalk m_AutoWalk;                         // +0x6BC10
    std::optional<ScriptAction> m_WaitingAction; // +0x6B840
    StatusReserve m_Reserved = StatusReserve::None; // +0x6BA48
    int32_t m_NextSpeedMode = 0;                 // +0x6B910
    ScriptAction::Arrival m_NextArrival = ScriptAction::Arrival::OnTheSpot;
    float m_NextIgnored = -1.0f;
    uint32_t m_ForbiddenNow = 0;      // +0x6B754
    uint32_t m_ForbiddenByScript = 0; // +0x6B75C
    float m_NoJumpSeconds = 0.0f;     // +0x6B954
    float m_PassingSeconds = 0.0f;    // +0x6B94C
    bool m_bIsSolid = true;           // +0x6B750
    bool m_bIsInWay = true;           // +0x6B751
    bool m_bIsForcedToStay = false;   // +0x5FE1A

    uint8_t m_PlayerNumber = 0;                                         // PlayerSeed::m_Number
    const PlayerParts* m_pPartsOfClothes = nullptr;                     // +0x64020
    const PlayerParts* m_pParts = nullptr;                              // +0x64018
    Wish m_LastMagic = Wish::None;                                      // +0x6B77C
    bool m_bHasWeaponInHand = false;                                    // +0x6BA51
    std::optional<std::array<std::string, 2>> m_WeaponBones;            // of the work of a ChangeWeaponAttach: in the hand, and away
    bool m_bShowsWeapon = true;                                         // +0x6BA52
    bool m_bMayDraw = true;                                             // +0x6BBF2, the other way round
    bool m_bProhibitsNeck = false;                                      // +0x6BA58
    bool m_bIsRelaxed = false;                                          // +0x6B761
    uint8_t m_ShootingMode = 0;                                         // +0x6B775
    bool m_bLandsHard = true;
    bool m_bLooksDownWithShots = true;                                  // +0x6BA4D, so at the start of every map: 0x1406C6860
    int32_t m_HeadBone = tp::mot::Cjf::kNoBone;                         // +0x62C48
    tp::K_MATH::CMatrix m_WeaponFrom;                                   // +0x6BA70
    lerp_parameter<float> m_WeaponWay = { 0.0f, 0.1f, 0.001f, 0.001f }; // +0x6BAB0, set up in 0x1406CB170
    player_neck_controller m_Neck;                                      // +0x6C5D8
    PlayerCollar m_Collar;                                              // +0x6E638
    const DamageSpec* m_pDamageSpec = nullptr;                          // +0x62D80
};

} // namespace snow
