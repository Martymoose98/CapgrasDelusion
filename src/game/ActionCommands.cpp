#include "game/ActionCommands.h"

#include <array>
#include <cmath>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"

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

/** @brief Not built: the choice of weapons, so it is always the first kind, the swords. */
static void CallForWeaponKind(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    Executor.Call(Command.As<command::CallListByWeaponKind>().m_Lists[0].Get());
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
    const auto& Motion = Command.As<command::PlayMotionByWeapon>();
    ActorActionBody& Actor = GetActor(Executor);
    Actor.PlayActionMotion(Motion.m_Motions[Actor.GetWeaponInHand()].Get(), Motion.m_StartFrame, Motion.m_BlendFrames, Motion.m_BlendCurve);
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
    WaitUntilFrame(Executor, Command.As<command::WaitForFrameByWeaponKind>().m_Frames[0]);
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

    case Flags::Flag_NoDash:
        Actor.GetController().StopDash(Raised.m_Value == 0);
        break;

    case Flags::Flag_DashMayBegin:
        Actor.GetController().m_bDashMayBegin = true;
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
static constexpr char kWeaponState[] = "actions that put the weapon away";
static constexpr char kMagicSpeed[] = "slower motions while magic is held (MotionSpeedOnMagicCharge)";
static constexpr char kInputDirection[] = "actions that hold the stick's direction (ForceInputDirection)";
static constexpr char kCancel[] = "what may cut an action short, beside walking (ActionCancel)";
static constexpr char kFootSteps[] = "steps and what they leave behind (FootStepReserve)";
static constexpr char kFeet[] = "feet that find the ground (FootIKType)";
static constexpr char kBones[] = "how cloth and hair swing during an action (SetBonePhysicsRate)";
static constexpr char kDamage[] = "whether the player can be hurt during an action (DamageHitStatus)";
static constexpr char kEffect[] = "effects of an action (Effect)";
static constexpr char kSound[] = "sounds of an action (Sound)";
static constexpr char kBlur[] = "a blurred picture during an action (CameraBlur)";
static constexpr char kCamera[] = "what an action does to the camera (CameraDistanceOffset, CameraAnglePitch and others)";

static std::array<Handler, kCommandTypes> MakeHandlers(void)
{
    std::array<Handler, kCommandTypes> Handlers = {};

    Handlers[command::CallList::kType] = &CallListNamed;
    Handlers[command::WaitForever::kType] = &WaitForever;
    Handlers[command::WaitTime::kType] = &WaitTime;
    Handlers[command::CallListByPlayer::kType] = &CallForPlayer;
    Handlers[command::CallListByWeaponKind::kType] = &CallForWeaponKind;
    Handlers[command::CallListByArmed::kType] = &CallForArmed;
    Handlers[command::CallListByWeapon::kType] = &CallForWeapon;
    Handlers[command::CallListByDirection::kType] = &CallForDirection;
    Handlers[command::CallListByScript::kType] = &CallForScript;
    Handlers[command::CallListByMap::kType] = &CallForMap;
    Handlers[command::CallListByMessage::kType] = &CallForMessage;
    Handlers[command::CallListByMessage::kTypeOfStateBefore] = &CallForMessage;
    Handlers[command::ReserveCallCommandList::kType] = &LeaveMessage;
    Handlers[command::ReserveCallCommandList::kTypeForNextState] = &LeaveMessage;
    Handlers[command::PlayMotionByWeapon::kType] = &PlayMotion;
    Handlers[command::MotionSpeed::kType] = &SetMotionSpeed;
    Handlers[command::SetBlends::kType] = &SetBlends;
    Handlers[command::WaitForFrame::kType] = &WaitForFrame;
    Handlers[command::WaitForFrameByWeaponKind::kType] = &WaitForFrameByWeaponKind;
    Handlers[command::WaitForMotionEnd::kType] = &WaitForMotionEnd;
    Handlers[command::WaitForBlend::kType] = &WaitForBlend;
    Handlers[command::MotionNALL::kType] = &SetRootMotion;
    Handlers[command::SpeedControl::kType] = &SetSpeedFactor;
    Handlers[command::RunnerMoveType::kType] = &SetSpeedDirection;
    Handlers[command::ForceMoveType::kType] = &ForceMove;
    Handlers[command::RaiseFlag::kType] = &RaiseFlag;

    // What standing, walking and jumping ask for beside. The numbers are the types.
    Handlers[27] = &DoNothing<0x140678EF0, kWeaponState>;
    Handlers[59] = &DoNothing<0x14067CED0, kMagicSpeed>;
    Handlers[87] = &DoNothing<0x14067BA10, kInputDirection>;
    Handlers[105] = &DoNothing<0x140677BD0, kCancel>;
    Handlers[108] = &DoNothing<0x14067B8B0, kFootSteps>;
    Handlers[109] = &DoNothing<0x14067B7D0, kFeet>;
    Handlers[118] = &DoNothing<0x14067EB70, kBones>;
    Handlers[131] = &DoNothing<0x14067B360, kDamage>;
    Handlers[139] = &DoNothing<0x14067BDC0, kEffect>;
    Handlers[142] = &DoNothing<0x14067DD90, kSound>;
    Handlers[147] = &DoNothing<0x14067BF30, kSound>;
    Handlers[149] = &DoNothing<0x14067A5E0, kBlur>;
    Handlers[192] = &DoNothing<0x14067A6B0, kCamera>;
    Handlers[194] = &DoNothing<0x14067AC20, kCamera>;
    Handlers[195] = &DoNothing<0x14067ABD0, kCamera>;
    Handlers[200] = &DoNothing<0x14067A430, kCamera>;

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
