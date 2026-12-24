#include "game/ActionCommands.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>

#include "capgras/Log.h"
#include "game/ActionEffects.h"
#include "game/ActionSounds.h"
#include "game/ActorActionBody.h"
#include "game/BattleStatus.h"
#include "game/CCamera.h"
#include "game/CameraShaker.h"
#include "game/FightCommands.h"
#include "game/FootSteps.h"
#include "game/GameProgress.h"
#include "game/GameRandom.h"
#include "game/GuardWalk.h"
#include "game/PadShakes.h"
#include "game/PlayableManager.h"
#include "game/ScreenEffects.h"
#include "game/PlayerNeckController.h"
#include "game/ScreenFade.h"
#include "game/WeaponMan.h"

namespace snow
{

using tp::fwk::ActionCommand;
using tp::fwk::ActionCommandExecutorBase;
using Handler = ActionCommandExecutorBase::Handler;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr size_t kCommandTypes = 241; // 0x140696390 fills so many places

static ActorActionBody& GetActor(const ActionCommandExecutorBase& Executor) noexcept
{
    return static_cast<const ActionCommandExecutor&>(Executor).GetActor();
}

static void CallListNamed(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    Executor.Call(Command.As<command::CallList>().m_List.m_Hash);
}

static void CallForPlayer(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (const uint8_t Player = GetActor(Executor).GetPlayerNumber(); Player < command::CallListByPlayer::kPlayers)
    {
        Executor.Call(Command.As<command::CallListByPlayer>().m_Lists[Player].Get());
    }
}

static void CallForWeaponKind(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (const uint8_t Kind = GetActor(Executor).GetWeaponKind(); Kind < command::CallListByWeaponKind::kWeapons)
    {
        Executor.Call(Command.As<command::CallListByWeaponKind>().m_Lists[Kind].Get());
    }
}

static void CallForWeaponNumber(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByWeaponNumber>();
    const std::span<const command::CallListByWeaponNumber::Entry> Entries(Lists.m_Entries.Get(), Lists.m_Count);
    const auto Found =
        std::find_if(Entries.begin(), Entries.end(), [](const auto& Entry) { return Entry.m_Weapon == WeaponMan::GetChosen(); });

    Executor.Call(Found != Entries.end() ? Found->m_List.Get() : Lists.m_Default.Get());
}

static void CallByChance(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByChance>();
    const std::span<const command::CallListByChance::Entry> Entries(Lists.m_Entries.Get(), Lists.m_Count);
    float Sum = 0.0f;

    for (const auto& Entry : Entries)
    {
        Sum += std::max(Entry.m_Weight, 0.0f);
    }

    const float Drawn = GameRandom::GetShare() * Sum;
    float Passed = 0.0f;

    for (const auto& Entry : Entries)
    {
        Passed += std::max(Entry.m_Weight, 0.0f);

        if (Entry.m_Weight > 0.0f && Passed >= Drawn)
        {
            Executor.Call(Entry.m_List.Get());

            return;
        }
    }
}

static void CallForBattle(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByBattle>();
    const BattleStatus::State State = BattleStatus::GetInstance().GetState();

    Executor.Call((State == BattleStatus::State::Battle ? Lists.m_Battle
                   : State == BattleStatus::State::Near ? Lists.m_Near
                                                        : Lists.m_None)
                      .Get());
}

/** @brief Not built: what a fight, an event and a load on the shoulders say to it (0x1406BF9C0). */
static void CallForMayDraw(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByMayDraw>();
    Executor.Call(GetActor(Executor).MayDraw() ? Lists.m_MayDraw.Get() : Lists.m_MayNot.Get());
}

static void CallForFlag(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByFlag>();
    const char* pList = Lists.m_Otherwise.Get();

    for (const auto& Entry : std::span(Lists.m_Entries.Get(), static_cast<size_t>(Lists.m_Count)))
    {
        const GameProgress::Set Which = Entry.m_bOfNewVersion != 0 ? GameProgress::Set::Snow : GameProgress::Set::Game;

        if (GameProgress::GetInstance().IsFlagOn(Which, Entry.m_Flag))
        {
            pList = Entry.m_List.Get();
            break;
        }
    }

    Executor.Call(pList);
}

static void CallForModeTime(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByModeTime>();
    Executor.Call(GetActor(Executor).GetController().m_ModeTime >= Lists.m_Seconds ? Lists.m_Later.Get() : Lists.m_Before.Get());
}

static void CallForArmed(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByArmed>();
    Executor.Call(GetActor(Executor).GetWeaponInHand() != 0 ? Lists.m_Armed.Get() : Lists.m_Unarmed.Get());
}

static void CallForWeapon(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    Executor.Call(Command.As<command::CallListByWeapon>().m_Lists[GetActor(Executor).GetWeaponInHand()].Get());
}

static void CallForDirection(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    using Choice = command::CallListByDirection::Choice;

    const auto& Lists = Command.As<command::CallListByDirection>();
    const ActorActionBody& Actor = GetActor(Executor);
    const CVector& Stick = Actor.GetStick();

    if (Lists.m_StickLength <= 0.0f || tp::K_MATH::GetLength(Stick) < Lists.m_StickLength)
    {
        Executor.Call(Lists.m_None.Get());
        return;
    }

    const CVector Direction = tp::K_MATH::GetDirection(Stick);
    const float Ahead = tp::K_MATH::DotProduct(Actor.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), Direction);
    const float Left = tp::K_MATH::DotProduct(Actor.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn), Direction);
    const char* const pSide = Left > 0.0f ? Lists.m_Left.Get() : Lists.m_Right.Get();
    const char* const pFrontOrBack = Ahead > 0.0f ? Lists.m_Front.Get() : Lists.m_Back.Get();

    switch (Lists.m_Choice)
    {
    case Choice::Nearest:
        Executor.Call(std::fabs(Ahead) >= std::fabs(Left) ? pFrontOrBack : pSide);
        break;

    case Choice::FrontBack:
        Executor.Call(pFrontOrBack);
        break;

    case Choice::LeftRight:
        Executor.Call(pSide);
        break;

    case Choice::FrontOrSide:
        Executor.Call(Ahead > 0.0f ? pFrontOrBack : pSide);
        break;

    case Choice::BackOrSide:
        Executor.Call(Ahead > 0.0f ? pSide : pFrontOrBack);
        break;

    default:
        Executor.Call(Lists.m_None.Get());
        break;
    }
}

static void CallForScript(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByScript>();
    const std::optional<int32_t> SpeedMode = GetActor(Executor).GetScriptSpeedMode();

    Executor.Call(SpeedMode.has_value() ? Lists.m_ByScript[*SpeedMode == 1 ? 1 : 0].Get() : Lists.m_Free.Get());
}

/** @brief Not built: the lists for some maps, of which the library is one. */
static void CallForMap(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    Executor.Call(Command.As<command::CallListByMap>().m_Default.Get());
}

static void CallForMessage(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByMessage>();
    ActorActionBody& Actor = GetActor(Executor);
    const bool Forget = Lists.m_bForget != 0;
    const command::ReserveCallCommandList* const pLeft = Command.m_Type == command::CallListByMessage::kTypeOfStateBefore
                                                             ? Actor.FindMessageOfStateBefore(Lists.m_Message.Get(), Forget)
                                                             : Actor.FindMessage(Lists.m_Message.Get(), Forget);

    Executor.Call(pLeft != nullptr ? pLeft->m_List.Get() : Lists.m_Default.Get());
}

static void LeaveMessage(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).LeaveMessage(Command.As<command::ReserveCallCommandList>(),
                                    Command.m_Type == command::ReserveCallCommandList::kTypeForNextState);
}

static void PlayMotion(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Motion = Command.As<command::PlayMotion>();
    GetActor(Executor).PlayActionMotion(Motion.m_Motion.Get(), Motion.m_StartFrame, Motion.m_BlendFrames, Motion.m_BlendCurve);
}

static void PlayMotionByPartner(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    static constexpr float kPi = std::numbers::pi_v<float>;
    static constexpr float kRadiansPerDegree = kPi / 180.0f;

    ActorActionBody& Actor = GetActor(Executor);
    const auto& Choice = Command.As<command::PlayMotionByPartner>();
    const auto* const pPlayer = dynamic_cast<const ActorPlayable*>(&Actor);
    const CActor* const pPartner = pPlayer != nullptr ? pPlayer->GetTalkPartner() : nullptr;
    const char* pName = Choice.m_Front.Get();

    if (pPartner != nullptr)
    {
        const tp::K_MATH::CVector Way = pPartner->GetPosition() - Actor.GetPosition();
        const float Aside = std::remainder(std::atan2(Way.m_X, Way.m_Z) - Actor.GetYaw(), 2.0f * kPi);

        if (Aside < Choice.m_RightDegrees * kRadiansPerDegree)
        {
            pName = Choice.m_Right.Get();
        }
        else if (Aside > Choice.m_LeftDegrees * kRadiansPerDegree)
        {
            pName = Choice.m_Left.Get();
        }
    }

    Actor.PlayActionMotion(pName, Choice.m_StartFrame, Choice.m_BlendFrames, Choice.m_BlendCurve);

    if (Choice.m_Loop == 1)
    {
        Actor.GetMotionWork().SetLoop(true);
    }
}

static void SetFace(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Face = Command.As<command::ActionFacialType>();

    if (Face.m_Look < FaceSpec::kLooks)
    {
        GetActor(Executor).GetFace().Ask(ActorFace::Asker::Action, static_cast<ActorFace::Look>(Face.m_Look),
                                         { Face.m_BlendFrames, Face.m_Choice, Face.m_StartFrame });
    }
}

static void PlayReservedMotion(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).PlayReservedMotion(Command.As<command::PlayReservedMotion>());
}

static void ReserveMotion(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).ReserveMotion(Command.As<command::ReserveMotion>());
}

static void SetBodyTurn(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).SetBodyTurn(static_cast<BodyTurn>(Command.As<command::BodyRotateType>().m_Turn));
}

/** @brief Always the first one in a map that is seen in another way. */
static void CallForCamera(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    using Mode = command::CallListByCamera::Mode;

    static constexpr size_t kFront = 0;
    static constexpr size_t kBack = 1;
    static constexpr size_t kLeft = 2;
    static constexpr size_t kRight = 3;

    const auto& Lists = Command.As<command::CallListByCamera>();
    const ActorActionBody& Actor = GetActor(Executor);
    const tp::K_MATH::CMatrix& Camera = CameraManager::GetInstance().GetMatrix();
    const tp::K_MATH::CVector Look = Actor.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const float Ahead = tp::K_MATH::DotProduct(Look, Camera.GetColumn(tp::K_MATH::kForwardColumn));
    const float Aside = tp::K_MATH::DotProduct(Look, Camera.GetColumn(0));
    const size_t Side = Aside <= 0.0f ? kRight : kLeft;
    size_t Which = kFront;

    if (Actor.HasUsualView())
    {
        switch (Lists.m_Mode)
        {
        case Mode::Nearest:
            Which = std::fabs(Ahead) < std::fabs(Aside) ? Side : Ahead < 0.0f ? kBack : kFront;
            break;

        case Mode::FrontOrBack:
            Which = Ahead <= 0.0f ? kBack : kFront;
            break;

        case Mode::LeftOrRight:
            Which = Side;
            break;

        case Mode::FrontOrSides:
            Which = Ahead <= 0.0f ? Side : kFront;
            break;

        case Mode::BackOrSides:
            Which = Ahead <= 0.0f ? kBack : Side;
            break;
        }
    }

    Executor.Call(Lists.m_Lists[Which].Get());
}

static void PlayMotionOfHand(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Motion = Command.As<command::PlayMotionByWeapon>();
    ActorActionBody& Actor = GetActor(Executor);
    Actor.PlayActionMotion(Motion.m_Motions[Actor.GetWeaponInHand()].Get(), Motion.m_StartFrame, Motion.m_BlendFrames, Motion.m_BlendCurve);
}

static void PlayMotionOfKind(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Motion = Command.As<command::PlayMotionByWeaponKind>();
    ActorActionBody& Actor = GetActor(Executor);

    if (const uint8_t Kind = Actor.GetWeaponKind(); Kind < command::CallListByWeaponKind::kWeapons)
    {
        Actor.PlayActionMotion(Motion.m_Motions[Kind].Get(), Motion.m_StartFrame, Motion.m_BlendFrames, Motion.m_BlendCurve);
    }
}

static void SetNeckActive(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (player_neck_controller* const pNeck = GetActor(Executor).GetNeck())
    {
        const auto& Neck = Command.As<command::NeckRotationActive>();
        pNeck->SetActive(player_neck_controller::Switch::Action, Neck.m_bActive != 0, Neck.m_bAtOnce != 0);
    }
}

static void SetNeckSpeed(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (player_neck_controller* const pNeck = GetActor(Executor).GetNeck())
    {
        pNeck->SetSpeed(Command.As<command::NeckRotationSpeedRate>().m_Rate);
    }
}

static void SetMotionShare(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Rate = Command.As<command::SetBonePhysicsRate>();

    if (Rate.m_Scope <= static_cast<uint8_t>(ActorActionModel::Scope::State))
    {
        GetActor(Executor).SetMotionShare(Rate.m_Joint.Get(), Rate.m_MotionShare, Rate.m_Seconds,
                                          static_cast<ActorActionModel::Scope>(Rate.m_Scope));
    }
}

static void BlurCamera(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Blur = Command.As<command::CameraBlur>();

    if (Blur.m_Scope > command::CameraBlur::kForGood)
    {
        return;
    }

    ScreenEffects::GetInstance().SetCameraBlur(Blur.m_Seconds, Blur.m_Strength, Blur.m_Decay);

    if (Blur.m_Scope < command::CameraBlur::kForGood)
    {
        GetActor(Executor).KeepCameraBlur(static_cast<ActorActionModel::Scope>(Blur.m_Scope));
    }
}

static void AttachWeapon(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Bones = Command.As<command::ChangeWeaponAttach>();
    GetActor(Executor).SetWeaponBones(Bones.m_InHand.Get(), Bones.m_Away.Get());
}

static void SetNeckToBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (player_neck_controller* const pNeck = GetActor(Executor).GetNeck())
    {
        pNeck->SetLooksAtBook(Command.As<command::NeckRotationToWhiteBook>().m_bActive != 0);
    }
}

static void CallForLockOn(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByLockOn>();
    Executor.Call(GetActor(Executor).IsLockedOn() ? Lists.m_Locked.Get() : Lists.m_Not.Get());
}

static void CallForFade(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Lists = Command.As<command::CallListByFade>();
    const ScreenFade& Fade = ScreenFade::GetInstance();

    if (Fade.GetCover() >= 1.0f && Fade.HasSettled())
    {
        Executor.Call(Lists.m_Covered.Get());
    }
    else if (!Fade.IsMoving() && (Fade.GetCover() == 0.0f || !Fade.HasSettled()))
    {
        Executor.Call(Lists.m_Clear.Get());
    }
    else
    {
        const float ToCome = Fade.GetCoverToCome();
        Executor.Call(ToCome >= 1.0f ? Lists.m_Covers.Get() : ToCome > 0.0f ? Lists.m_Clear.Get() : Lists.m_Clears.Get());
    }
}

static void CallForMagic(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    static constexpr int32_t kMagicCount = 11;

    const auto& Lists = Command.As<command::CallListByMagic>();
    const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();
    bool HasMagic = false;

    for (int32_t Magic = 0; pBook != nullptr && pBook->IsPresent() && Magic < kMagicCount; ++Magic)
    {
        HasMagic = HasMagic || GameProgress::GetInstance().HasMagic(Magic);
    }

    Executor.Call(HasMagic ? Lists.m_WithMagic.Get() : Lists.m_Without.Get());
}

static void CallForSideOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        const auto& Lists = Command.As<command::CallListBySideOfBook>();
        const ActorWhiteBook::Side Where = pBook->GetSide();
        Executor.Call(Where == ActorWhiteBook::Side::Right   ? Lists.m_Right.Get()
                      : Where == ActorWhiteBook::Side::Above ? Lists.m_Above.Get()
                                                             : Lists.m_Left.Get());
    }
}

/** @brief The book while an action leads it, or null. */
static ActorWhiteBook* FindLedBook(void) noexcept
{
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    return pBook != nullptr && pBook->IsPresent() && pBook->GetMode() == ActorWhiteBook::Mode::Acts ? pBook : nullptr;
}

static void PlayMotionOfBook(ActionCommandExecutorBase& /*Executor*/, const ActionCommand& Command)
{
    if (ActorWhiteBook* const pBook = FindLedBook())
    {
        const auto& Motion = Command.As<command::PlayMotionOfBook>();
        pBook->PlayMotion(Motion.m_Motion.Get(), Motion.m_bLoops != 0, Motion.m_bOnlyIfOther != 0, Motion.m_BlendFrames,
                          Motion.m_StartFrame);
        pBook->SetMotionSpeed(Motion.m_Speed);
    }
}

static void WaitForMotionOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (const ActorWhiteBook* const pBook = FindLedBook();
        pBook != nullptr && !pBook->IsMotionAt(Command.As<command::WaitForMotionOfBook>().m_Frame))
    {
        Executor.Wait();
    }
}

static void WaitForMotionEndOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& /*Command*/)
{
    if (const ActorWhiteBook* const pBook = FindLedBook(); pBook != nullptr && !pBook->HasMotionEnded())
    {
        Executor.Wait();
    }
}

static void LeadBook(ActionCommandExecutorBase& /*Executor*/, const ActionCommand& Command)
{
    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        const auto& Lead = Command.As<command::BookForceChaseParam>();
        pBook->Lead(&Lead.m_Location, { Lead.m_Angles[0], Lead.m_Angles[1], Lead.m_Angles[2] });
    }
}

static void StopLeadingBook(ActionCommandExecutorBase& /*Executor*/, const ActionCommand& /*Command*/)
{
    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        pBook->Lead(nullptr, {});
    }
}

static void SetSideOfBook(ActionCommandExecutorBase& /*Executor*/, const ActionCommand& Command)
{
    const auto& Location = Command.As<command::BookLocationType>();
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    if (pBook == nullptr)
    {
        return;
    }

    if (Location.m_bGoesBack == 0 || Location.m_Scope == command::BookLocationType::kForGood)
    {
        pBook->SetSide(static_cast<ActorWhiteBook::Side>(Location.m_Side));
    }
    else
    {
        pBook->SetSideOfAction(static_cast<ActorWhiteBook::Side>(Location.m_Side));
    }
}

static void LimitWayOfBook(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Limit = Command.As<command::BookDeltaLimitAxis>();
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    if (pBook == nullptr)
    {
        return;
    }

    using Axes = command::BookDeltaLimitAxis::Axes;
    const tp::K_MATH::CMatrix Whose = Limit.m_Axes == Axes::Book     ? pBook->GetMatrix()
                                      : Limit.m_Axes == Axes::Place  ? pBook->GetPlace()
                                      : Limit.m_Axes == Axes::Player ? GetActor(Executor).GetMatrix()
                                      : Limit.m_Axes == Axes::Camera ? CameraManager::GetInstance().GetMatrix()
                                                                     : tp::K_MATH::CMatrix();
    pBook->LimitWay(Whose, { Limit.m_Rates[0], Limit.m_Rates[1], Limit.m_Rates[2] });
}

static void SetMotionSpeed(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).GetMotionWork().SetSpeed(Command.As<command::MotionSpeed>().m_Speed);
}

static void SetBlends(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).SetNextBlends(Command.As<command::SetBlends>());
}

static void WaitForever(ActionCommandExecutorBase& Executor, const ActionCommand&) { Executor.Wait(); }

static void RestartList(ActionCommandExecutorBase& Executor, const ActionCommand&) { Executor.Restart(); }

static void WaitFromHere(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    Executor.WaitFor(static_cast<float>(Command.As<command::WaitFromHere>().m_Frames) / kFramesPerSecond);
}

static void WaitTime(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (Executor.GetListTime() < static_cast<float>(Command.As<command::WaitTime>().m_Frames) / kFramesPerSecond)
    {
        Executor.Wait();
    }
}

static void WaitUntilFrame(ActionCommandExecutorBase& Executor, float Frame)
{
    if (Frame >= 0.0f && !GetActor(Executor).IsAtFrame(Frame))
    {
        Executor.Wait();
    }
}

static void WaitForFrame(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    WaitUntilFrame(Executor, Command.As<command::WaitForFrame>().m_Frame);
}

static void WaitForFrameByWeaponKind(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (const uint8_t Kind = GetActor(Executor).GetWeaponKind(); Kind < command::CallListByWeaponKind::kWeapons)
    {
        WaitUntilFrame(Executor, Command.As<command::WaitForFrameByWeaponKind>().m_Frames[Kind]);
    }
}

static void WaitForMotionEnd(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const float Before = Command.As<command::WaitForMotionEnd>().m_FramesBefore;
    const ActorActionBody& Actor = GetActor(Executor);
    const float Frame = static_cast<float>(Actor.GetMotionWork().GetFrameCount()) - 1.0f - Before;
    const bool IsThere = Before > 0.0f ? Frame < 0.0f || Actor.IsAtFrame(Frame) : Actor.GetMotionWork().HasEnded();

    if (!IsThere)
    {
        Executor.Wait();
    }
}

static void WaitForBlend(ActionCommandExecutorBase& Executor, const ActionCommand&)
{
    if (GetActor(Executor).GetMotionWork().IsBlending())
    {
        Executor.Wait();
    }
}

static void SetRootMotion(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Root = Command.As<command::MotionNALL>();

    if (Root.m_Part == command::MotionNALL::Part::Way)
    {
        GetActor(Executor).SetRootWayRate(Root.m_Rate, Root.m_bAlongStick != 0);
    }
    else if (Root.m_Part == command::MotionNALL::Part::Turn)
    {
        GetActor(Executor).SetRootTurnRate(Root.m_Rate);
    }
}

static void SetSpeedFactor(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Factor = Command.As<command::SpeedControl>();

    if (Factor.m_Kind >= command::SpeedControl::kKinds)
    {
        return;
    }

    const Rate Which = static_cast<Rate>(static_cast<uint8_t>(Rate::TopSpeed) + Factor.m_Kind);
    GetActor(Executor).SetRate(Which, Factor.m_Factor);

    if (Which == Rate::TopSpeed)
    {
        GetActor(Executor).SetBrakesAtOnce(Factor.m_bAtOnce != 0);
    }
}

static void SetSpeedDirection(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Type = Command.As<command::RunnerMoveType>();

    if (Type.m_bOnGround != 0)
    {
        GetActor(Executor).SetGroundDirection(static_cast<SpeedDirection>(Type.m_Direction));
    }

    if (Type.m_bInAir != 0)
    {
        GetActor(Executor).SetAirDirection(static_cast<SpeedDirection>(Type.m_Direction));
    }
}

static void ForceInputDirection(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Force = Command.As<command::ForceInputDirection>();
    ActorActionBody& Actor = GetActor(Executor);
    Actor.SetForcedInput(Force.m_bIsOn != 0 ? &Force : nullptr);

    if (Force.m_bIsOn == 0 && Force.m_bMovesAtOnce != 0)
    {
        Actor.GetController().m_bNextKindIsOld = true;
    }
}

static void PushAlong(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Power = Command.As<command::OuterPowerByAngle>();
    ActorActionBody& Actor = GetActor(Executor);
    Actor.PushByAction(Power, Actor.GetDirectionAt(Power.m_Angle));
}

static void PushToTarget(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Power = Command.As<command::OuterPowerToTarget>();
    ActorActionBody& Actor = GetActor(Executor);
    const std::optional<tp::K_MATH::CVector> Target = Actor.GetTargetPlace();
    tp::K_MATH::CVector Direction = Actor.GetDirectionAt(0.0f);

    if (Target)
    {
        const tp::K_MATH::CVector Way = *Target - static_cast<const CActor&>(Actor).GetWaist();
        const tp::K_MATH::CVector Over = { Way.m_X, Power.m_bLevel != 0 ? 0.0f : Way.m_Y, Way.m_Z };
        Direction = tp::K_MATH::GetLength(Over) > 0.0f ? tp::K_MATH::GetDirection(Over) : tp::K_MATH::CVector{ 0.0f, 0.0f, 1.0f };
    }

    Actor.PushByAction(Power, Direction);
}

/** @brief A command that ends in an empty function of the game: 0x14003CC50, or the player's slot 225, 0x14003EA60 (read). */
static void DoAsLittle(ActionCommandExecutorBase&, const ActionCommand&) {}

/** @brief One of the commands with a number for a layer of the camera. */
template <typename T, ActionLayer Layer, float T::* Value>
static void SetCameraLayer(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const T& Set = Command.As<T>();
    bool Adds = false;

    if constexpr (requires { Set.m_bAdds; })
    {
        Adds = Set.m_bAdds == 1;
    }

    GetActor(Executor).GetActionCamera().Apply(Set, Layer, { Set.*Value, 0.0f, 0.0f }, Adds, Set.m_bEndsByHand != 0);
}

static void SetCameraOffset(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Set = Command.As<command::CameraTargetPosOffset>();
    GetActor(Executor).GetActionCamera().Apply(Set, ActionLayer::Offset, { Set.m_Offset[0], Set.m_Offset[1], Set.m_Offset[2] },
                                               Set.m_bAdds == 1, Set.m_bEndsByHand != 0);
}

static void SetCameraPitch(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Set = Command.As<command::CameraAnglePitch>();
    ActorActionBody& Actor = GetActor(Executor);
    const float OfBody = Set.m_bInWorld != 0 ? 0.0f : CCamera::GetPitchOf(Actor.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));
    Actor.GetActionCamera().Apply(Set, ActionLayer::Pitch, { Set.m_Pitch + OfBody, 0.0f, 0.0f }, false, false);
}

static void ShakeCamera(ActionCommandExecutorBase&, const ActionCommand& Command)
{
    if (const char* const pName = Command.As<command::ShakeCamera>().m_Name.Get())
    {
        camera_shaker::GetInstance().ShakeByName(pName, ShakeLayer::Action);
    }
}

static void ShakePad(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& Shake = Command.As<command::ShakePad>();

    const auto* const pPlayer = dynamic_cast<const ActorPlayable*>(&GetActor(Executor));

    if (pPlayer == nullptr || pPlayer->KeepsPadStill())
    {
        return;
    }

    if (Shake.m_When == command::ShakePad::When::Always)
    {
        PadShakes::GetInstance().Play(Shake.m_Name.Get());
    }
    else
    {
        capgras::NotBuilt(0x140688DD0, "a pad that shakes only when the blow of the action has met something");
    }
}

static void SetModeActions(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    const auto& New = Command.As<command::ModeActions>();
    const char* const pPrefix = New.m_Prefix.Get();

    if (New.m_BodyUse >= static_cast<uint8_t>(BodyUse::UpperBody))
    {
        capgras::NotBuilt(0x14066F750, "actions for the upper body alone, while the legs do something else");

        return;
    }

    GetActor(Executor).SetModeActions(pPrefix != nullptr ? pPrefix : "", static_cast<BodyUse>(New.m_BodyUse), New.m_bGoesOn != 0);
}

static void SetVerticalSpeed(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    static constexpr float kSecondsPerFrame = 1.0f / 60.0f; // 0.016666668 in retail

    const auto& Wanted = Command.As<command::VerticalSpeed>();
    GetActor(Executor).SetVerticalSpeed(Wanted.m_Speed, static_cast<float>(Wanted.m_Frames) * kSecondsPerFrame, Wanted.m_bOnlyInAir != 0);
}

static void ForceMove(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    GetActor(Executor).SetMoveSetting(static_cast<MoveSetting>(Command.As<command::ForceMoveType>().m_MoveType));
}

static void RaiseFlag(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    using Flags = command::RaiseFlag;

    ActorActionBody& Actor = GetActor(Executor);
    const Flags& Raised = Command.As<Flags>();

    switch (Raised.m_Flag)
    {
    case Flags::Flag_StopRise:
        Actor.SetRiseSpeed(0.0f);
        break;

    case Flags::Flag_MayJump:
        Actor.SetMayJump(true);
        break;

    case Flags::Flag_MayNotJump:
        Actor.SetMayJump(false);
        break;

    case Flags::Flag_Draws:
    case Flags::Flag_PutsAway:
        Actor.SetWeaponAfterAction(Raised.m_Flag == Flags::Flag_Draws);
        break;

    case Flags::Flag_WeaponInHand:
    case Flags::Flag_WeaponAway:
        Actor.SetWeaponInHand(Raised.m_Flag == Flags::Flag_WeaponInHand);
        Actor.SetWeaponAfterAction(std::nullopt);
        break;

    case Flags::Flag_MoveWeapon:
        Actor.MoveWeapon(Raised.m_Number);
        break;

    case Flags::Flag_NoDash:
        Actor.GetController().StopDash(Raised.m_Value == 0);
        break;

    case Flags::Flag_DashMayBegin:
        Actor.GetController().m_bDashMayBegin = true;
        break;

    case Flags::Flag_MustGoOn:
    case Flags::Flag_GestureMayStop:
        Actor.RaiseFlag(Raised);
        break;

    case Flags::Flag_MayStop:
        Actor.LowerFlag(Flags::Flag_MustGoOn);
        break;

    case Flags::Flag_GestureGoesOn:
        Actor.LowerFlag(Flags::Flag_GestureMayStop);
        break;

    case Flags::Flag_MayLean:
        Actor.SetMayLean(true);
        break;

    case Flags::Flag_MayNotLean:
        Actor.SetMayLean(false);

        if (Raised.m_Value != 0)
        {
            Actor.StandUpright(true);
        }

        break;

    case Flags::Flag_Upright:
        Actor.StandUpright(Raised.m_Value != 0);
        break;

    default:
        if (RaiseFightFlag(Actor, Raised))
        {
            break;
        }

        Actor.RaiseFlag(Raised);

        if (Raised.m_Flag >= Flags::kPlainFlags)
        {
            capgras::NotBuilt(0x14069AAB0, "most of the flags that actions raise");
        }

        break;
    }
}

/** @brief A command that is not built; the address is that of retail's handler. */
template <uint64_t Address, const char* What>
static void DoNothing(ActionCommandExecutorBase&, const ActionCommand&)
{
    capgras::NotBuilt(Address, What);
}

// The words in brackets are the classes that the commands leave behind, from RTTI.
static constexpr char kMagicSpeed[] = "slower motions while magic is held (MotionSpeedOnMagicCharge)";
static constexpr char kFeet[] = "feet that find the ground (FootIKType)";
static constexpr char kGlitch[] = "a picture that breaks up during an action";
static constexpr char kYaw[] = "a camera that an action turns aside (CameraAngleYaw)";
static constexpr char kTargetCamera[] = "the camera of a guard at the right moment (TargetCamera)";

static std::array<Handler, kCommandTypes> MakeHandlers(void)
{
    std::array<Handler, kCommandTypes> Handlers = {};

    Handlers[command::CallList::kType] = &CallListNamed;
    Handlers[command::WaitForever::kType] = &WaitForever;
    Handlers[command::RestartList::kType] = &RestartList;
    Handlers[command::WaitFromHere::kType] = &WaitFromHere;
    Handlers[command::WaitTime::kType] = &WaitTime;
    Handlers[command::CallListByPlayer::kType] = &CallForPlayer;
    Handlers[command::CallListByWeaponKind::kType] = &CallForWeaponKind;
    Handlers[command::CallListByWeaponNumber::kType] = &CallForWeaponNumber;
    Handlers[command::CallListByChance::kType] = &CallByChance;
    Handlers[command::CallListByBattle::kType] = &CallForBattle;
    Handlers[command::CallListByMayDraw::kType] = &CallForMayDraw;
    Handlers[command::CallListByModeTime::kType] = &CallForModeTime;
    Handlers[command::CallListByFlag::kType] = &CallForFlag;
    Handlers[command::CallListByArmed::kType] = &CallForArmed;
    Handlers[command::CallListByWeapon::kType] = &CallForWeapon;
    Handlers[command::CallListByDirection::kType] = &CallForDirection;
    Handlers[command::CallListByScript::kType] = &CallForScript;
    Handlers[command::CallListByMap::kType] = &CallForMap;
    Handlers[command::CallListByMessage::kType] = &CallForMessage;
    Handlers[command::CallListByMessage::kTypeOfStateBefore] = &CallForMessage;
    Handlers[command::ReserveCallCommandList::kType] = &LeaveMessage;
    Handlers[command::ReserveCallCommandList::kTypeForNextState] = &LeaveMessage;
    Handlers[command::PlayMotion::kType] = &PlayMotion;
    Handlers[command::PlayMotionByWeapon::kType] = &PlayMotionOfHand;
    Handlers[command::PlayMotionByPartner::kType] = &PlayMotionByPartner;
    Handlers[command::ActionFacialType::kType] = &SetFace;
    Handlers[command::PlayReservedMotion::kType] = &PlayReservedMotion;
    Handlers[command::ReserveMotion::kType] = &ReserveMotion;
    Handlers[command::BodyRotateType::kType] = &SetBodyTurn;
    Handlers[command::CallListByCamera::kType] = &CallForCamera;
    Handlers[command::PlayMotionByWeaponKind::kType] = &PlayMotionOfKind;
    Handlers[command::NeckRotationActive::kType] = &SetNeckActive;
    Handlers[command::NeckRotationSpeedRate::kType] = &SetNeckSpeed;
    Handlers[command::CallListByLockOn::kType] = &CallForLockOn;
    Handlers[command::CallListByFade::kType] = &CallForFade;
    Handlers[command::SetBonePhysicsRate::kType] = &SetMotionShare;
    Handlers[command::ChangeWeaponAttach::kType] = &AttachWeapon;
    Handlers[command::CameraBlur::kType] = &BlurCamera;
    Handlers[command::CallListByMagic::kType] = &CallForMagic;
    Handlers[command::CallListBySideOfBook::kType] = &CallForSideOfBook;
    Handlers[command::NeckRotationToWhiteBook::kType] = &SetNeckToBook;
    Handlers[command::PlayMotionOfBook::kType] = &PlayMotionOfBook;
    Handlers[command::WaitForMotionOfBook::kType] = &WaitForMotionOfBook;
    Handlers[command::WaitForMotionOfBook::kTypeForEnd] = &WaitForMotionEndOfBook;
    Handlers[command::BookForceChaseParam::kType] = &LeadBook;
    Handlers[command::BookForceChaseParam::kTypeOfEnd] = &StopLeadingBook;
    Handlers[command::BookLocationType::kType] = &SetSideOfBook;
    Handlers[command::BookDeltaLimitAxis::kType] = &LimitWayOfBook;
    Handlers[command::MotionSpeed::kType] = &SetMotionSpeed;
    Handlers[command::SetBlends::kType] = &SetBlends;
    Handlers[command::WaitForFrame::kType] = &WaitForFrame;
    Handlers[command::WaitForFrameByWeaponKind::kType] = &WaitForFrameByWeaponKind;
    Handlers[command::WaitForMotionEnd::kType] = &WaitForMotionEnd;
    Handlers[command::WaitForBlend::kType] = &WaitForBlend;
    Handlers[command::MotionNALL::kType] = &SetRootMotion;
    Handlers[command::SpeedControl::kType] = &SetSpeedFactor;
    Handlers[command::VerticalSpeed::kType] = &SetVerticalSpeed;
    Handlers[command::RunnerMoveType::kType] = &SetSpeedDirection;
    Handlers[command::ForceMoveType::kType] = &ForceMove;
    Handlers[command::ModeActions::kType] = &SetModeActions;
    Handlers[command::RaiseFlag::kType] = &RaiseFlag;
    Handlers[command::ForceInputDirection::kType] = &ForceInputDirection;
    Handlers[command::OuterPowerByAngle::kType] = &PushAlong;
    Handlers[command::OuterPowerByAngle::kSameType] = &PushAlong;
    Handlers[command::OuterPowerToTarget::kType] = &PushToTarget;

    // 0x14067A660, 0x14067AB80 and 0x14067A520
    for (const uint32_t Type : { 181u, 183u, 186u })
    {
        Handlers[Type] = &DoAsLittle;
    }

    using enum ActionLayer;
    Handlers[command::CameraFov::kType] = &SetCameraLayer<command::CameraFov, View, &command::CameraFov::m_Degrees>;
    Handlers[command::CameraDistanceOffset::kType] =
        &SetCameraLayer<command::CameraDistanceOffset, Distance, &command::CameraDistanceOffset::m_Metres>;
    Handlers[command::CameraTargetLerpRate::kType] =
        &SetCameraLayer<command::CameraTargetLerpRate, FollowRate, &command::CameraTargetLerpRate::m_Rate>;
    Handlers[command::CameraTargetYLerpRate::kType] =
        &SetCameraLayer<command::CameraTargetYLerpRate, HeightRate, &command::CameraTargetYLerpRate::m_Rate>;
    Handlers[command::CameraTargetPosOffset::kType] = &SetCameraOffset;
    Handlers[command::CameraAnglePitch::kType] = &SetCameraPitch;
    Handlers[command::ShakeCamera::kType] = &ShakeCamera;

    // Those with files of their own.
    AddEffectCommands(Handlers);
    AddSoundCommands(Handlers);
    AddFootStepCommands(Handlers);
    AddRimFlashCommands(Handlers);

    // What standing, walking and jumping ask for beside. The numbers are the types.
    Handlers[59] = &DoNothing<0x14067CED0, kMagicSpeed>;
    Handlers[109] = &DoNothing<0x14067B7D0, kFeet>;

    // Nobody moves, turns or strikes in another way without these. 14 does nothing in retail either: its handler is empty.
    Handlers[14] = &DoAsLittle;
    Handlers[152] = &DoAsLittle; // 0x14067C5B0 asks for a motion blur, which retail never draws (docs/renderer.md, section 9.9)
    Handlers[150] = &DoNothing<0x14067E080, kGlitch>;
    Handlers[command::ShakePad::kType] = &ShakePad;
    Handlers[199] = &DoNothing<0x14067A4D0, kYaw>;
    Handlers[207] = &DoNothing<0x14067F1B0, kTargetCamera>;

    AddFightHandlers(Handlers);
    AddGuardWalkCommands(Handlers);

    return Handlers;
}

static std::span<const Handler> GetHandlers(void)
{
    static const std::array<Handler, kCommandTypes> s_Handlers = MakeHandlers();

    return s_Handlers;
}

ActionCommandExecutor::ActionCommandExecutor(ActorActionBody& Actor) noexcept : ActionCommandExecutorBase(GetHandlers()), m_Actor(Actor) {}

bool ActionCommandExecutor::Play(const char* Name)
{
    if (!Has(Name))
    {
        return false;
    }

    m_Actor.OnActionStart(Name);

    return ActionCommandExecutorBase::Play(Name);
}

} // namespace snow
