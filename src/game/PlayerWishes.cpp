/** @brief What the buttons for fighting make the player do: the part of snow::ActorPlayable that has to do with it. */
#include <algorithm>
#include <iterator>
#include <memory>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/BuddyTurn.h"
#include "game/BattleStatus.h"
#include "game/CPlayerParam.h"
#include "game/CSnowCamera.h"
#include "game/FightCommands.h"
#include "game/GameProgress.h"
#include "game/HitEffects.h"
#include "game/HitStop.h"
#include "game/PlayableManager.h"
#include "game/PlayerSpec.h"
#include "game/StateActionAttack.h"
#include "game/StateActionDodge.h"
#include "game/StateActionGuard.h"
#include "game/StateActionMagicCharge.h"
#include "game/StateActionMove.h"
#include "game/WeaponMan.h"

namespace snow
{

/** @brief What a magic of the save's slots is among the wishes. 0x14063E5D0 (read). */
static Wish GetWishOfMagic(int32_t Magic) noexcept
{
    static constexpr int32_t kFirst = 1;
    static constexpr int32_t kWishes[] = { 1, 0, 5, 8, 7, 6, 11, 12, 10, 9, 13, 14 };

    const int32_t Index = Magic - kFirst;

    return Index >= 0 && Index < static_cast<int32_t>(std::size(kWishes)) ? static_cast<Wish>(kWishes[Index]) : Wish::None;
}

/** @brief And the other way round. 0x14063DB30 (read). */
static int32_t GetMagicOfWish(Wish Which) noexcept
{
    static constexpr int32_t kMagics[] = { 3, 6, 5, 4, 10, 9, 7, 8 };

    const int32_t Index = static_cast<int32_t>(Which) - static_cast<int32_t>(Wish::FirstMagic);

    return Index >= 0 && Index < static_cast<int32_t>(std::size(kMagics)) ? kMagics[Index] : 0;
}

void ActorPlayable::SetInput(const PlayerInput& Input, float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;

    m_Input = Input;

    const float LongPress = m_pCommon != nullptr ? m_pCommon->m_LongPress : 0.0f;
    const float LongPressView = m_pCommon != nullptr ? m_pCommon->m_LongPressView : 0.0f;
    WishButton Any;

    // 0x1406B2430 (read).
    for (size_t Index = 0; Index < m_Buttons.size(); ++Index)
    {
        WishButton& Button = m_Buttons[Index];
        const bool WasHeld = Button.m_bHeld;
        Button.m_bHeld = (Input.m_FightHeld & (1u << Index)) != 0;
        Button.m_bPressed = Button.m_bHeld && !WasHeld;
        Button.m_bReleased = !Button.m_bHeld && WasHeld;
        Button.m_bLong = false;

        if (!Button.m_bHeld)
        {
            Button.m_Frames = 0.0f;
        }
        else if (WasHeld)
        {
            const float Long = Index == static_cast<size_t>(FightButton::LockOn) ? LongPressView : LongPress;
            const float Before = Button.m_Frames;
            Button.m_Frames += Seconds * kFramesPerSecond;
            Button.m_bLong = Before < Long && Button.m_Frames >= Long;
        }

        Any.m_bHeld |= Button.m_bHeld;
        Any.m_bPressed |= Button.m_bPressed;
        Any.m_bLong |= Button.m_bLong;
        Any.m_bReleased |= Button.m_bReleased;
    }

    if (!m_bKeepsWishes)
    {
        return;
    }

    // The latest button takes the place of what was kept: 0x1406BCB40 (read).
    for (size_t Index = 0; Index < m_Buttons.size(); ++Index)
    {
        const WishButton& Button = m_Buttons[Index];
        WishButton& Kept = m_KeptButtons[Index];
        Kept.m_bHeld = Any.m_bHeld ? Button.m_bHeld : Kept.m_bHeld;
        Kept.m_bPressed = Any.m_bPressed ? Button.m_bPressed : Kept.m_bPressed;
        Kept.m_bLong = Any.m_bLong ? Button.m_bLong : Kept.m_bLong;
        Kept.m_bReleased = Any.m_bReleased ? Button.m_bReleased : Kept.m_bReleased;
    }
}

Wish ActorPlayable::GetWishOf(FightButton Button) const noexcept
{
    switch (Button)
    {
    case FightButton::Light:
        return Wish::Light;

    case FightButton::Heavy:
        return m_bIsLimited ? Wish::Light : Wish::Heavy;

    case FightButton::LockOn:
        return Wish::None;

    default:
        break;
    }

    const GameSaveData& Save = GameProgress::GetInstance().GetData();
    const bool IsKaine = Save.m_bIsKaineStory == 1 || m_PlayerNumber == PlayerSeed::kKaine;
    const auto& Slots = IsKaine ? Save.m_KaineMagicSlots : Save.m_MagicSlots;
    const size_t Slot = static_cast<size_t>(Button) - static_cast<size_t>(FightButton::Slot1);

    return Slot < std::size(Slots) ? GetWishOfMagic(Slots[Slot]) : Wish::None;
}

ActorActionBody::WishButton ActorPlayable::GetWishButton(Wish Which, bool Always) const noexcept
{
    const ButtonStates& Buttons = m_bKeepsWishes && !Always ? m_KeptButtons : m_Buttons;
    WishButton Result;

    for (size_t Index = 0; Index < Buttons.size(); ++Index)
    {
        if (GetWishOf(static_cast<FightButton>(Index)) != Which)
        {
            continue;
        }

        Result.m_bHeld |= Buttons[Index].m_bHeld;
        Result.m_bPressed |= Buttons[Index].m_bPressed;
        Result.m_bLong |= Buttons[Index].m_bLong;
        Result.m_bReleased |= Buttons[Index].m_bReleased;
    }

    return Result;
}

/** @brief The bits of +0x6B754 that forbid a wish. */
static uint32_t GetForbidding(Wish Which) noexcept
{
    switch (Which)
    {
    case Wish::Heavy:
        return Forbidden_Attack | Forbidden_Heavy;

    case Wish::Light:
    case Wish::Finisher:
        return Forbidden_Attack;

    case Wish::Dodge:
        return Forbidden_Dodge;

    case Wish::Guard:
        return Forbidden_Guard;

    default:
        return Forbidden_Magic;
    }
}

bool ActorPlayable::CanDo(Wish Which, bool Always) const noexcept
{
    const ActionStateController& Controller = GetController();
    const bool IsOverFloor = GetAirTime() > 0.0f;
    const int32_t AirCount = Controller.m_AirCounts[static_cast<size_t>(Which)];

    if (!IsAlive() || (!Always && !Controller.m_Cancel.AllowsPressed(Which) && !Controller.m_Cancel.AllowsHeld(Which)))
    {
        return false;
    }

    const bool IsAttack = Which != Wish::Dodge && Which != Wish::Guard;

    if (IsForbidden(GetForbidding(Which)) || (IsAttack && IsOverFloor && IsForbidden(Forbidden_AttackInAir)))
    {
        return false;
    }

    switch (Which)
    {
    case Wish::Light:
    {
        // In the air one row of quick blows; at the start of the story one blow.
        const AttackKey& Last = Controller.m_LastAttack;
        const bool IsInRow = Last.IsValid() && Last.m_Kind == AttackKey::Kind::Light && !m_bIsLimited;

        return !IsOverFloor || IsInRow || AirCount <= 0;
    }

    case Wish::Heavy:
        return !m_bIsLimited;

    case Wish::Dodge:
        return !IsOverFloor || AirCount <= 0;

    case Wish::Guard:
        return true;

    default:
        break;
    }

    if (Which < Wish::FirstMagic || Which > Wish::LastMagic)
    {
        return false;
    }

    const PlayableManager& Players = PlayableManager::GetInstance();
    const auto* const pNumbers = dynamic_cast<const CPlayerParam*>(GetParameters());

    if (pNumbers == nullptr || Players.GetBook() == nullptr || !Players.GetBook()->IsPresent())
    {
        return false;
    }

    if (const ActionMagicBase* const pMagic = m_Magic.Find(Which); pMagic != nullptr && pMagic->GetState() == ActionMagicBase::State::Held)
    {
        return true;
    }

    const MagicSpecPackage* const pSpec = Players.FindMagicSpec();

    return pSpec != nullptr && GameProgress::GetInstance().HasMagic(GetMagicOfWish(Which)) &&
           pNumbers->GetMagic() >= pSpec->GetHead(Which).m_Cost;
}

bool ActorPlayable::IsAskedFor(Wish Which) const noexcept
{
    return GetController().m_Cancel.AllowsPressed(Which) && GetWishButton(Which).m_bPressed;
}

bool ActorPlayable::DecideBlow(Wish Which)
{
    using Situation = AttackKey::Situation;

    ActionStateController& Controller = GetController();

    if (!CanDo(Which))
    {
        return false;
    }

    AttackKey Key;

    if (IsAskedFor(Which))
    {
        Key.m_Press = AttackKey::Press::Pressed;
    }
    else if (Controller.m_Cancel.AllowsHeld(Which) && GetWishButton(Which).m_bLong)
    {
        Key.m_Press = AttackKey::Press::Held;
    }
    else
    {
        return false;
    }

    Key.m_Step = 1;
    Key.m_Place = GetAirTime() > 0.0f ? AttackKey::Place::Air : AttackKey::Place::Ground;
    Key.m_Kind = Which == Wish::Heavy ? AttackKey::Kind::Heavy : AttackKey::Kind::Light;
    Key.m_Weapon = static_cast<AttackKey::Weapon>(GetWeaponKind());
    Key.m_Situation = Situation::Usual;
    Key.m_DodgeSide = AttackKey::kNoSide;

    // Not built: out of a turn on the run.
    if (!Controller.m_bActsAsUsual && dynamic_cast<const StateActionJustGuard*>(GetState()) != nullptr)
    {
        Key.m_Situation = Situation::JustGuard;
    }
    else if (Controller.m_bOutOfJump)
    {
        Key.m_Situation = Situation::Jump;
    }
    else if (Controller.m_bDashes)
    {
        Key.m_Situation = Situation::Dash;
    }
    else if (Controller.m_bOutOfDodge)
    {
        Key.m_Situation = Situation::Dodge;
        Key.m_DodgeSide = Controller.m_DodgeSide;
    }

    // A combo that began in a dash or out of a dodge stays one.
    const AttackKey& Last = Controller.m_LastAttack;

    if (Last.IsValid() && GetCurrentWish() == Which && (Last.m_Situation == Situation::Dash || Last.m_Situation == Situation::Dodge))
    {
        Key.m_Situation = Last.m_Situation;
    }

    if (!Key.Resolve(*this))
    {
        return false;
    }

    RequestState(std::make_unique<StateActionAttack>(*this, Key, Which));

    return true;
}

void ActorPlayable::DecideMoving(void)
{
    using What = ActionCancel::What;

    ActionStateController& Controller = GetController();
    const ActionCancel& Cancel = Controller.m_Cancel;
    bool Moves = false;

    switch (Controller.m_Mode)
    {
    case MoveMode::Walk:
    case MoveMode::Run:
    case MoveMode::Dash:
        Moves = Cancel.Allows(What::Move) || (Cancel.Allows(What::OnGround) && !IsInAir());
        break;

    case MoveMode::Jump:
    case MoveMode::SecondJump:
        Moves = Cancel.Allows(What::Jump) && Controller.m_bHasJustJumped;
        break;

    case MoveMode::Fall:
        Moves = Cancel.Allows(What::Fall);
        break;

    case MoveMode::Land:
        Moves = Cancel.Allows(What::OnGround);
        break;

    default:
        break;
    }

    if (Moves && !IsJustMoving())
    {
        RequestState(std::make_unique<StateActionMove>(*this));
    }
}

bool ActorPlayable::IsInAttack(void) const noexcept
{
    return dynamic_cast<const StateActionAttack*>(GetState()) != nullptr && !GetController().m_bActsAsUsual;
}

/** @brief What a magic is called in the names of actions. 0x14063DA90 (read). */
static AttackKey::Kind GetKindOfMagic(Wish Which) noexcept
{
    static constexpr int32_t kKinds[] = { 2, 3, 4, 5, 6, 7, 8, 9 };

    const int32_t Index = static_cast<int32_t>(Which) - static_cast<int32_t>(Wish::FirstMagic);

    return static_cast<AttackKey::Kind>(kKinds[std::clamp(Index, 0, static_cast<int32_t>(std::size(kKinds)) - 1)]);
}

const char* ActorPlayable::GetWordOfMagic(Wish Which) noexcept
{
    static constexpr const char* kWords[] = { "bbullet", "blance", "bhand", "bzslash", "bglance", "bwall", "bround", "bdrain" };

    const int32_t Index = static_cast<int32_t>(Which) - static_cast<int32_t>(Wish::FirstMagic);

    return kWords[std::clamp(Index, 0, static_cast<int32_t>(std::size(kWords)) - 1)];
}

bool ActorPlayable::PoseWithMagic(void)
{
    const ActionStateController& Controller = GetController();
    const MoveMode Mode = Controller.m_Mode;
    const bool Stands = Mode == MoveMode::Stand || Mode == MoveMode::Brake || Mode == MoveMode::Land;
    const ActionMagicBase* const pMagic = m_Magic.FindHeld();

    if (!Stands || pMagic == nullptr || !pMagic->ChangesStance() || pMagic->IsQuick() || tp::K_MATH::GetLength(GetStick()) > 0.0f ||
        !Controller.m_Cancel.Allows(ActionCancel::What::Charge) || dynamic_cast<const StateActionMagicCharge*>(GetState()) != nullptr)
    {
        return false;
    }

    RequestState(std::make_unique<StateActionMagicCharge>(*this, pMagic->GetWish()));

    return true;
}

bool ActorPlayable::LetMagicGo(Wish Which, AttackKey::Press How)
{
    using Situation = AttackKey::Situation;

    const ActionStateController& Controller = GetController();
    const AttackKey& Last = Controller.m_LastAttack;

    AttackKey Key;
    Key.m_Step = 1;
    Key.m_Press = How;
    Key.m_Place = GetAirTime() > 0.0f ? AttackKey::Place::Air : AttackKey::Place::Ground;
    Key.m_Kind = GetKindOfMagic(Which);
    Key.m_Situation = Situation::Usual;
    Key.m_DodgeSide = AttackKey::kNoSide;

    if (IsInAttack())
    {
        const bool IsAfterBlow = Last.IsValid() && (Last.m_Kind == AttackKey::Kind::Light || Last.m_Kind == AttackKey::Kind::Heavy);
        Key.m_Situation = IsAfterBlow ? Situation::InAttack : Situation::JustGuard;
    }
    else if (Controller.m_bOutOfJump)
    {
        Key.m_Situation = Situation::Jump;
    }
    else if (Controller.m_bDashes)
    {
        Key.m_Situation = Situation::Dash;
    }
    else if (Controller.m_bOutOfDodge)
    {
        Key.m_Situation = Situation::Dodge;
        Key.m_DodgeSide = Controller.m_DodgeSide;
    }

    if (!Key.Resolve(*this))
    {
        return false;
    }

    RequestState(std::make_unique<StateActionAttack>(*this, Key, Which));

    return true;
}

bool ActorPlayable::DecideMagic(Wish Which)
{
    using State = ActionMagicBase::State;
    using Press = AttackKey::Press;

    ActionMagicBase* const pMagic = m_Magic.Find(Which);
    const WishButton Button = GetWishButton(Which, true);
    const bool IsBlast = Which == Wish::FirstMagic;

    // The blast is let go whatever the player does, the others when the action lets them in.
    if (pMagic != nullptr && pMagic->GetState() == State::Held && CanDo(Which, IsBlast))
    {
        if (!pMagic->IsHasty() && !Button.m_bReleased && Button.m_bHeld)
        {
            return false;
        }

        if (!IsBlast)
        {
            if (LetMagicGo(Which, pMagic->IsQuick() ? Press::Pressed : Press::Charged))
            {
                return true;
            }

            pMagic->SetState(State::Ends);

            return false;
        }

        if (IsInAttack() && GetController().m_Cancel.AllowsPressed(Which))
        {
            if (LetMagicGo(Which, pMagic->GetSteps() > 0 ? Press::Charged : Press::Pressed))
            {
                return true;
            }

            pMagic->SetState(State::Shoots);
        }
        else if (!pMagic->IsHasty())
        {
            pMagic->SetState(State::Shoots);
        }

        return false;
    }

    if (GetController().m_bIsMagicAction)
    {
        return false;
    }

    // While another one is held the button has to go down for this one.
    const bool IsAsked = m_Magic.FindHeld() != nullptr ? Button.m_bPressed : Button.m_bHeld;

    if (IsAsked && CanDo(Which, true))
    {
        m_Magic.Begin(Which, IsInAttack());
    }
    else if (IsAsked && Button.m_bPressed && GameProgress::GetInstance().HasMagic(GetMagicOfWish(Which)))
    {
        RefuseMagic();
    }

    return false;
}

void ActorPlayable::DecideWishes(void)
{
    if (IsForbidden(Forbidden_Magic) && !m_Magic.IsEmpty())
    {
        m_Magic.Clear();
    }

    if (!HasFreeHands())
    {
        return; // neither blows nor magic, evading or guarding: the ladder has the buttons, or the door the hands
    }

    if (!AreHandsFree() || IsStatusReserved())
    {
        DecideMoving();

        return;
    }

    // In the order of the buttons; two of them can lie on one magic only when a script wants it.
    for (const FightButton Button : { FightButton::Slot1, FightButton::Slot2, FightButton::Slot3, FightButton::Slot4 })
    {
        if (const Wish Which = GetWishOf(Button); Which >= Wish::FirstMagic && Which <= Wish::LastMagic)
        {
            if (DecideMagic(Which))
            {
                return;
            }
        }
    }

    // The first one that is let in wins. Not built: after the blows the finisher.
    for (const Wish Which : { Wish::Light, Wish::Heavy })
    {
        if (DecideBlow(Which))
        {
            return;
        }
    }

    if (IsAskedFor(Wish::Dodge) && CanDo(Wish::Dodge))
    {
        capgras::NotBuilt(0x14058DED0, "evading round an enemy (StateActionRoundDodge): the player evades straight on");
        RequestState(std::make_unique<StateActionDodge>(*this, GetStick()));

        return;
    }

    if (CanDo(Wish::Guard))
    {
        // Not built: something at +0x3B8 of the controller keeps one from guarding with a button that is still held.
        const bool IsPressed = IsAskedFor(Wish::Guard);
        const bool IsHeld = GetController().m_Cancel.AllowsHeld(Wish::Guard) && GetWishButton(Wish::Guard).m_bHeld;

        if (IsPressed || IsHeld)
        {
            RequestState(std::make_unique<StateActionGuard>(*this, IsPressed, !IsPressed && GetController().m_bGuardGoesOn));

            return;
        }
    }

    if (!PoseWithMagic())
    {
        DecideMoving();
    }
}

void ActorPlayable::UpdateLockOn(void) noexcept
{
    const WishButton& Button = m_Buttons[static_cast<size_t>(FightButton::LockOn)];
    CSnowCamera& Camera = CSnowCamera::GetInstance();

    if (!AreHandsFree() || IsStatusReserved())
    {
        m_bLockOnWaits = false;
        m_Targets.Unlock();

        return;
    }

    m_bLockOnWaits = m_bLockOnWaits || Button.m_bPressed;

    if (m_bLockOnWaits && Button.m_bLong)
    {
        m_bLockOnWaits = false;
        Camera.LookFromBehind();
    }
    else if (m_bLockOnWaits && !Button.m_bHeld)
    {
        m_bLockOnWaits = false;

        if (m_Targets.IsLocked())
        {
            m_Targets.Unlock();
        }
        else if (!m_Targets.Lock())
        {
            Camera.LookFromBehind();
        }
    }
}

bool ActorPlayable::IsAimingAt(const CActor& Other) const noexcept
{
    const TargetFinder::Target* const pTarget = m_Targets.GetBest();

    return pTarget != nullptr && pTarget->m_Actor == Other.GetHandle();
}

void ActorPlayable::AimAtGuarded(const CActor* pWhom) noexcept
{
    static constexpr int32_t kFirstBall = 0;

    if (pWhom == nullptr)
    {
        m_Targets.Forget(TargetFinder::Reason::Guarded);

        return;
    }

    m_Targets.Remember(*pWhom, TargetFinder::Reason::Guarded, kFirstBall);

    if (m_Targets.IsLocked())
    {
        m_Targets.Lock(*pWhom);
    }
}

void ActorPlayable::KeepTarget(bool Value) noexcept
{
    const TargetFinder::Target* const pTarget = m_Targets.GetBest();
    const CActor* const pActor = Value && pTarget != nullptr ? CActor::Find(pTarget->m_Actor) : nullptr;

    if (pActor != nullptr)
    {
        m_Targets.Remember(*pActor, TargetFinder::Reason::ByAction, pTarget->m_Ball);
    }
    else if (!Value)
    {
        m_Targets.Forget(TargetFinder::Reason::ByAction);
    }
}

void ActorPlayable::StartTargetTurn(const command::RotateToActionTarget& Turn) noexcept
{
    m_TargetTurn.Start(Turn, *this, m_Targets, GetStick());
}

AttackStrength ActorPlayable::GetAttackStrength(void) const
{
    static constexpr uint32_t kFlagsOfWeapons[] = { DamageFlag_BySword, DamageFlag_ByLargeSword, DamageFlag_BySpear };

    const Param::ParameterSetAccessor* const pNumbers = GetParameters();
    const uint8_t Kind = GetWeaponKind();
    AttackStrength Strength;

    if (pNumbers == nullptr)
    {
        return Strength;
    }

    Strength.m_Life = pNumbers->GetAttack();
    Strength.m_Endurance = pNumbers->GetEnduranceAttack();
    Strength.m_Guard = pNumbers->GetGuardAttack();

    if (Kind < std::size(kFlagsOfWeapons))
    {
        Strength.m_LeastEndurance = m_pDamageSpec != nullptr ? m_pDamageSpec->m_LeastEndurance[Kind] : 0;
        Strength.m_Flags = kFlagsOfWeapons[Kind];
    }

    return Strength;
}

size_t ActorPlayable::GetSwingLevel(void) const noexcept
{
    const WeaponStrength* const pStrength = m_pWeapons->FindChosenStrength();

    return pStrength != nullptr ? m_pWeapons->GetSwingLevel(m_pNumbers->GetPower(), pStrength->m_Weight) : 0;
}

const HitRates* ActorPlayable::GetHitRates(const CActor& Target, const DamageInfo& Hit) const noexcept
{
    // The numbers of blows and magic that others do in the player's name, and the row for them.
    static constexpr int32_t kFirstOfOthers = 2;
    static constexpr int32_t kLastOfOthers = 11;
    static constexpr size_t kRowOfOthers = 3;

    if (m_pCommon == nullptr || (Target.GetKind() & Kind_Enemy) == 0)
    {
        return nullptr;
    }

    // Not built: those whose slot 53 says yes, and the blow with which a combo reaches its next grade (0x1406BAE50).
    const auto& Rows = m_pCommon->m_ToEnemy.m_Usual;

    if (Hit.m_Attacker == GetHandle())
    {
        const size_t Kind = GetWeaponKind();

        return Kind < kRowOfOthers ? &Rows[Kind] : nullptr;
    }

    return Hit.m_Number >= kFirstOfOthers && Hit.m_Number <= kLastOfOthers ? &Rows[kRowOfOthers] : nullptr;
}

void ActorPlayable::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    const BuddyTurn Turn(m_bIsBuddy);

    if (!Result.Has(DamageResult_None))
    {
        BattleStatus::GetInstance().Meet(Target, PlayableManager::GetInstance().FindBattleSetting());
        m_Targets.Remember(Target, TargetFinder::Reason::LastHit);
    }

    if (StateActionBase* const pState = GetState())
    {
        pState->OnOwnHit(Target, Result, Hit);
    }

    // Not built: the blur away from the place of a hit that takes a combo to its next grade (HitRates::m_BlurLength).
    if (Result.Has(DamageResult_Life) && Hit.m_pSpec != nullptr)
    {
        HitStop::GetInstance().Start(Hit.m_pSpec->m_Stop, Hit.m_pRates);
    }

    if (auto* const pAttacker = dynamic_cast<CActorModelBase*>(CActor::Find(Hit.m_Attacker)))
    {
        HitEffects::Show(*pAttacker, Target, Result, Hit);
    }
}

} // namespace snow
