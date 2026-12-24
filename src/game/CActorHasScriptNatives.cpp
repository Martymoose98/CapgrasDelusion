/** @brief The functions of the game that the programs of animals and bosses call: the program, motions, the actor, its target, its neck. */
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorPlayable.h"
#include "game/CActorHasScript.h"
#include "game/CActorPartner.h"
#include "game/CompanionMan.h"
#include "game/DropItems.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptNatives.h"
#include "libtp/math/VectorMath.h"

using namespace script_natives;
using Move = actor_state::Kind; // CActor has a Kind of its own
using actor_state::State;
using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

bool CActorHasScript::CallNative(uint32_t Number, Values Arguments)
{
    const auto Signed = static_cast<int32_t>(Number);
    bool LetsGo = false;

    const bool IsBuilt = CallProgramNative(Signed, Arguments, LetsGo) || CallPlaceNative(Signed, Arguments) ||
                         CallCollisionNative(Signed, Arguments) || CallMotionNative(Signed, Arguments) ||
                         CallActorNative(Signed, Arguments) || CallTargetNative(Signed, Arguments) || CallHitNative(Signed, Arguments) ||
                         CallNeckNative(Signed, Arguments);

    if (!IsBuilt)
    {
        if (m_MissingNatives.insert(Signed).second)
        {
            capgras::Log("the program of %s asks for function %d, which is not built", m_ProgramName.c_str(), Signed);
        }

        Push(Value(0.0f));
    }

    return LetsGo;
}

// ---- the program itself --------------------------------------------------------------------------------------------------------

void CActorHasScript::SetEvent(Event Which, const Value& Name) { m_Events[static_cast<size_t>(Which)] = FindFunction(Name); }

bool CActorHasScript::CallProgramNative(int32_t Number, Values Arguments, bool& LetsGo)
{
    const Value First = Arguments.empty() ? Value() : Arguments.front();

    switch (static_cast<ProgramNative>(Number))
    {
    case ProgramNative::SetPreReceiveDamage: SetEvent(Event::PreReceiveDamage, First); return true;
    case ProgramNative::SetHitAttack: SetEvent(Event::HitAttack, First); return true;
    case ProgramNative::SetHitGround: SetEvent(Event::HitGround, First); return true;
    case ProgramNative::SetMessage: SetEvent(Event::Message, First); return true;
    case ProgramNative::SetReceiveDamage: SetEvent(Event::ReceiveDamage, First); return true;
    case ProgramNative::SetHitWall: SetEvent(Event::HitWall, First); return true;
    case ProgramNative::SetHitObject: SetEvent(Event::HitObject, First); return true;
    case ProgramNative::SetHitObjectInRange: SetEvent(Event::HitObjectInRange, First); return true;
    case ProgramNative::SetDraw: SetEvent(Event::Draw, First); return true;
    case ProgramNative::SetEnd: SetEnd(FindFunction(First)); return true;

    case ProgramNative::GetKind: Push(Value(static_cast<float>(CActor::GetKind()))); return true;
    case ProgramNative::SetKind: CActor::SetKind(static_cast<uint32_t>(GetInt(Arguments, 0))); return true;

    case ProgramNative::ChangeState:
        ChangeState(Arguments);
        LetsGo = true;
        return true;

    case ProgramNative::ChangeMovement:
    case ProgramNative::ChangeMovementNow:
        ChangeMovement(Arguments, static_cast<ProgramNative>(Number) == ProgramNative::ChangeMovementNow);
        LetsGo = true;
        return true;

    case ProgramNative::GetMovementValue: Push(Value(GetMovementValue(GetText(First)))); return true;
    case ProgramNative::SetMovementValue: m_State.SetValue(GetText(First), GetFloat(Arguments, 1)); return true;
    case ProgramNative::Print: return true;
    case ProgramNative::IsRunning: Push(ToValue(TagScriptMachine::IsRunning(FindFunction(First)))); return true;
    case ProgramNative::HasRunBefore: Push(ToValue(TagScriptMachine::HasRunBefore(FindFunction(First)))); return true;

    // Whoever goes like this is really gone: nobody finds a body.
    case ProgramNative::RemoveSelf:
        if (!IsDead())
        {
            m_Numbers.SetFlag(Param::ParameterSetAccessor::Flag_NeverDies, false);
            SetLife(0);
            m_bIsGone = true;
        }

        LetsGo = true;
        return true;

    case ProgramNative::GetLifeSeconds: Push(Value(TagScriptMachine::GetLifeSeconds())); return true;
    case ProgramNative::GetMovementSeconds: Push(Value(m_NextState ? 0.0f : m_State.m_Seconds)); return true;
    case ProgramNative::GetStateSeconds: Push(Value(GetSeconds())); return true;
    case ProgramNative::GetStepSeconds: Push(Value(TagScriptMachine::GetStepSeconds())); return true;

    case ProgramNative::Wait:
        Wait(First.GetFloat());
        LetsGo = true;
        return true;

    // A middle, and how far from it at most.
    case ProgramNative::GetRandom:
        Push(Value(First.GetFloat() + GameRandom::GetFloat(-GetFloat(Arguments, 1), GetFloat(Arguments, 1))));
        return true;

    case ProgramNative::GetSquareRoot: Push(Value(std::sqrt(First.GetFloat()))); return true;

    // Whether the name of the model begins like that.
    case ProgramNative::IsModel:
    {
        const std::string_view Name = GetText(First);
        const std::string Own = GetModelName();
        const bool IsIt = Own.size() >= Name.size() && std::equal(Name.begin(), Name.end(), Own.begin(),
                                                                  [](unsigned char Left, unsigned char Right)
                                                                  { return std::tolower(Left) == std::tolower(Right); });
        Push(ToValue(IsIt));
        return true;
    }

    default: return false;
    }
}

/** @brief The function for each step, the one that runs, and what that one is given. */
void CActorHasScript::ChangeState(Values Arguments)
{
    static constexpr size_t kNames = 2;

    if (Arguments.size() < kNames)
    {
        return;
    }

    Change(FindFunction(Arguments[0]), FindFunction(Arguments[1]), Arguments.subspan(kNames));
}

// ---- movement ------------------------------------------------------------------------------------------------------------------

/**
 * @brief Which, and then the motion by its number, its last frame, the seconds of the change, its first frame and its speed.
 * @param Now else it waits for the next frame
 */
void CActorHasScript::ChangeMovement(Values Arguments, bool Now)
{
    static constexpr size_t kMotion = 1;
    static constexpr size_t kEndFrame = 2;
    static constexpr size_t kBlend = 3;
    static constexpr size_t kStartFrame = 4;
    static constexpr size_t kSpeed = 5;

    State New;
    New.m_Kind = static_cast<Move>(GetInt(Arguments, 0));

    switch (New.m_Kind)
    {
    case Move::None: break;

    // Whoever goes along a line has no speed of their own for the motion.
    case Move::Reaction:
    case Move::ReactionLoop: New.m_MotionSpeed = GetFloat(Arguments, kSpeed); [[fallthrough]];
    case Move::MainMove:
        New.m_Motion = GetInt(Arguments, kMotion);
        New.m_EndFrame = GetFloat(Arguments, kEndFrame);
        New.m_BlendSeconds = GetFloat(Arguments, kBlend);
        New.m_StartFrame = GetFloat(Arguments, kStartFrame);
        break;

    // They stand where they are, in the motion that they have.
    default:
        capgras::NotBuilt(0x140128C91, ("animals and bosses that jump by an equation, fly, or go by a navigation map: movement " +
                                        std::to_string(static_cast<int32_t>(New.m_Kind)))
                                           .c_str());
        New = {};
        New.m_Kind = Move::None;
        break;
    }

    m_NextState = New;

    if (Now)
    {
        EnterState();
    }
}

/** @brief 0x14012F490 for a motion that plays once, 0x1400E6250 for one in a loop (read), and what the state knows itself. */
float CActorHasScript::GetMovementValue(std::string_view Name) const
{
    const bool IsOnce = m_State.m_Kind == Move::Reaction;
    const float ToGo = m_State.m_MotionSpeed >= 0.0f ? m_State.m_EndFrame - GetFrame(0) : GetFrame(0) - m_State.m_EndFrame;

    // Whether something else may come: a loop has no end that it would have to wait for.
    if (Name == "imed")
    {
        return (m_State.HasMotion() && !IsOnce) || (IsOnce && ToGo <= 0.0f) ? 1.0f : 0.0f;
    }

    if (Name == "glfm" && IsOnce)
    {
        return ToGo;
    }

    return m_State.GetValue(Name, m_Matrix).value_or(0.0f);
}

/** @brief The motion, the seconds of the change, whether it loops, how it starts, its speed, its first frame and the channel. */
void CActorHasScript::PlayMotion(Values Arguments)
{
    static constexpr int32_t kStarts = 5; // of MotionOrder
    static constexpr size_t kBlend = 1;
    static constexpr size_t kLoops = 2;
    static constexpr size_t kStart = 3;
    static constexpr size_t kSpeed = 4;
    static constexpr size_t kFrame = 5;
    static constexpr size_t kChannel = 6;

    const int32_t Number = GetInt(Arguments, 0);
    const int32_t Channel = GetInt(Arguments, kChannel);

    if (Number < 0)
    {
        if (tp::mot::MotionChannel* const pChannel = GetMotion().IsCreated() ? GetMotion().GetChannel(Channel) : nullptr)
        {
            pChannel->Stop();
        }
    }
    else
    {
        const auto Start = static_cast<tp::mot::MotionOrder::Start>(std::clamp(GetInt(Arguments, kStart), 0, kStarts - 1));
        const int32_t Motion = FindMotion(Number);
        const float Frame = GetStartFrame(Motion, GetFloat(Arguments, kFrame), 1.0f);
        Play(Channel, Motion, GetFloat(Arguments, kLoops) != 0.0f, Start, GetFloat(Arguments, kBlend), GetFloat(Arguments, kSpeed), Frame);
    }

    m_LastMotion = Channel == 0 ? Number : m_LastMotion;

    // The lowest channel is the one of its movement.
    if (Channel == 0 && m_State.HasMotion())
    {
        m_State.m_Motion = Number;
        m_State.m_BlendSeconds = GetFloat(Arguments, kBlend);
    }
}

/**
 * @brief The player can press the button at it from now on, and its program hears of that with the symbol: the symbol of the marker, the
 * part of the model (below 0 the actor itself), from where the marker shows, the reach, and how far in degrees the player and it may be
 * turned away from each other. 0x140122672 with 0x14035CDE0 (read). Not built: the last value (+0x2C), which all animals give as 0.
 */
void CActorHasScript::AddActionTarget(Values Arguments)
{
    static constexpr size_t kPart = 1;
    static constexpr size_t kShows = 2;
    static constexpr size_t kReach = 3;
    static constexpr size_t kPlayerFacing = 4;
    static constexpr size_t kFacing = 5;
    static constexpr float kAnyHeight = -1.0f;

    const std::span<const ActionTarget> Others = ActionTargets::GetInstance().GetTargets();

    if (std::any_of(Others.begin(), Others.end(), [this](const ActionTarget& Next) { return Next.m_Actor == GetHandle(); }))
    {
        return;
    }

    const int32_t Part = GetInt(Arguments, kPart);
    ActionTarget New;
    New.m_Id = ActionTarget::kNoId;
    New.m_Actor = GetHandle();
    New.m_Place = Part < 0 ? GetMatrix() : GetPartPlace(Part);
    New.m_ShowDistance = GetFloat(Arguments, kShows);
    New.m_Reach = GetFloat(Arguments, kReach);
    New.m_ReachUp = kAnyHeight;
    New.m_LeastPlayerFacing = std::cos(GetFloat(Arguments, kPlayerFacing) * kRadiansPerDegree);
    New.m_LeastFacing = std::cos(GetFloat(Arguments, kFacing) * kRadiansPerDegree);
    New.m_Symbol = GetInt(Arguments, 0);
    ActionTargets::GetInstance().Add(New);
}

bool CActorHasScript::CallMotionNative(int32_t Number, Values Arguments)
{
    const int32_t Index = GetInt(Arguments, 0);
    tp::mot::MotionChannel* const pChannel = GetMotion().IsCreated() ? GetMotion().GetChannel(Index) : nullptr;

    switch (static_cast<MotionNative>(Number))
    {
    case MotionNative::SetScale:
    {
        static constexpr float kLeast = 0.001f; // 0x140ABDC10
        static constexpr size_t kAxes = 3;

        const bool HasAxes = Arguments.size() == kAxes;
        const auto GetSize = [&](size_t Axis) { return std::max(GetFloat(Arguments, HasAxes ? Axis : 0), kLeast); };
        SetModelScale({ GetSize(0), GetSize(1), GetSize(2) });
        return true;
    }

    case MotionNative::SetSpeed:
        if (tp::mot::MotionChannel* const pLowest = GetMotion().IsCreated() ? GetMotion().GetChannel(0) : nullptr)
        {
            pLowest->SetSpeed(GetFloat(Arguments, 0));
        }
        return true;

    case MotionNative::GetMotion: Push(Value(static_cast<float>(m_State.HasMotion() ? m_State.m_Motion : m_LastMotion))); return true;
    case MotionNative::GetFrame: Push(Value(GetFrame(Index))); return true;
    case MotionNative::GetFrameCount: Push(Value(static_cast<float>(GetFrameCount(FindMotion(Index))))); return true;
    case MotionNative::PlayMotion: PlayMotion(Arguments); return true;

    case MotionNative::SetChannelWeight:
        if (pChannel != nullptr)
        {
            pChannel->SetWeight(GetFloat(Arguments, 1), 0.0f);
        }
        return true;

    case MotionNative::GetChannelWeight: Push(Value(pChannel != nullptr ? pChannel->GetWeight() : 0.0f)); return true;

    case MotionNative::ShowParts:
        CActorModelBase::ShowParts(static_cast<uint32_t>(Index), GetFloat(Arguments, 1) != 0.0f);
        return true;

    case MotionNative::FindBone:
        Push(Value(static_cast<float>(Arguments.empty() ? -1 : CActorModelBase::FindBone(std::string(GetText(Arguments[0])).c_str()))));
        return true;

    default: return false;
    }
}

// ---- the actor -----------------------------------------------------------------------------------------------------------------

/** @brief 0x140114900 (read): not below 1 for who cannot die. */
void CActorHasScript::SetLife(int32_t Life) noexcept
{
    const bool NeverDies = m_Numbers.Is(Param::ParameterSetAccessor::Flag_NeverDies);
    m_Numbers.SetLife(Life > 0 ? Life : NeverDies ? 1 : 0);
    m_Numbers.SetFlag(Param::ParameterSetAccessor::Flag_Alive, m_Numbers.GetLife() > 0);
}

bool CActorHasScript::CallActorNative(int32_t Number, Values Arguments)
{
    const int32_t Index = GetInt(Arguments, 0);
    const bool IsTimer = Index >= 0 && static_cast<size_t>(Index) < kTimers;
    const bool IsOn = GetFloat(Arguments, 0) != 0.0f;

    switch (static_cast<ActorNative>(Number))
    {
    case ActorNative::SetLife: SetLife(Index); return true;
    case ActorNative::GetLife: Push(Value(static_cast<float>(m_Numbers.GetLife()))); return true;
    case ActorNative::SetBodyOffset: m_WaistOffset = GetVector(Arguments, 0); return true;
    case ActorNative::SetRadius: m_Radius = GetFloat(Arguments, 0); return true;
    case ActorNative::GetRadius: Push(Value(CActor::GetRadius())); return true;
    case ActorNative::SetHitRadius: m_HitRadius = GetFloat(Arguments, 0); return true;
    case ActorNative::SetHeights_maybe:
    case ActorNative::SetHeight_maybe: m_Height_maybe = GetFloat(Arguments, 0); return true;
    case ActorNative::SetWeight: m_Weight = GetFloat(Arguments, 0); return true;
    case ActorNative::GetWeight: Push(Value(m_Weight)); return true;

    case ActorNative::SetLooksOut: m_bLooksOut = IsOn; return true;
    case ActorNative::SetKeepsOthersOut: m_bKeepsOthersOut = IsOn; return true;
    case ActorNative::SetSolid: m_bIsSolid = IsOn; return true;
    case ActorNative::SetHasBalls: m_bHasBalls = IsOn; return true;
    case ActorNative::SetUnhittable: SetUnhittableTime(GetFloat(Arguments, 0)); return true;

    // Nobody who asks for these is built, or was found.
    case ActorNative::SetOtherRadius:
    case ActorNative::SetUnknown177:
    case ActorNative::SetFlag_maybe:
    case ActorNative::SetTumbles_maybe:
    case ActorNative::SetUnknown474: return true;

    // Below 0 what its attacks are worth, else one of four numbers of its row.
    case ActorNative::GetAttack:
    {
        static constexpr int32_t kAttack = -1;

        const int32_t Rest[] = { m_Sheet.m_BlowsToFall, m_Sheet.m_LaterMarks[0], m_Sheet.m_LaterMarks[1], m_Sheet.m_Unknown7C };
        const int32_t Own = Index == kAttack ? m_Sheet.m_Attack : m_Sheet.m_MagicAttack_maybe;
        Push(Value(static_cast<float>(Index < 0 ? Own : static_cast<size_t>(Index) < std::size(Rest) ? Rest[Index] : 0)));
        return true;
    }

    case ActorNative::GetSheetValue:
    {
        const float Rest[] = { m_Sheet.m_LifeShares[0], m_Sheet.m_LifeShares[1], m_Sheet.m_LifeShares[2], m_Sheet.m_Unknown8C };
        Push(Value(Index >= 0 && static_cast<size_t>(Index) < std::size(Rest) ? Rest[Index] : 0.0f));
        return true;
    }

    case ActorNative::GetSheetTime:
        Push(Value(Index >= 0 && static_cast<size_t>(Index) < std::size(m_Sheet.m_Unknown20) ? m_Sheet.m_Unknown20[Index] : 0.0f));
        return true;

    case ActorNative::GetEagerness: Push(Value(m_Sheet.m_Eagerness)); return true;
    case ActorNative::GetSightDistance: Push(Value(m_Sheet.m_SightDistance_maybe)); return true;
    case ActorNative::GetSightAngle: Push(Value(m_Sheet.m_SightAngle_maybe)); return true;

    case ActorNative::GetTimer: Push(Value(IsTimer ? m_Timers[static_cast<size_t>(Index)] : kNoTimer)); return true;

    case ActorNative::SetTimer:
        if (IsTimer)
        {
            m_Timers[static_cast<size_t>(Index)] = GetFloat(Arguments, 1);
        }
        return true;

    case ActorNative::SetStance: m_Stance = static_cast<Stance>(Index); return true;
    case ActorNative::SetSurfaceOffset: m_SurfaceOffset = GetFloat(Arguments, 0); return true;
    case ActorNative::SetSteepestPitch: m_SteepestPitch = GetFloat(Arguments, 0) * kRadiansPerDegree; return true;
    case ActorNative::IsTurn: Push(ToValue(CActorHasScript::IsTurn(static_cast<uint32_t>(Index)))); return true;

    case ActorNative::SendToScript: ScriptCallbacks::GetInstance().AnnounceMessage(Index); return true;
    case ActorNative::GetGroup: Push(Value(static_cast<float>(ScriptActors::GetInstance().GetId(*this)))); return true;
    case ActorNative::TellGroup: TellGroup(Arguments); return true;

    case ActorNative::EndScriptAction:
        if (const std::function<void(void)> OnDone = std::exchange(m_OnScriptDone, nullptr))
        {
            OnDone();
        }
        return true;

    case ActorNative::LeaveItem: DropItems::GetInstance().Leave(*this, m_Sheet.m_DropItem_maybe, IsLeftWithItems()); return true;

    case ActorNative::LeaveWord: capgras::NotBuilt(0x140124120, "the words that enemies leave"); return true;

    case ActorNative::AddActionTarget: AddActionTarget(Arguments); return true;
    case ActorNative::RemoveActionTarget: ActionTargets::GetInstance().RemoveOf(GetHandle()); return true;

    case ActorNative::SetStepSounds:
    case ActorNative::SetOtherSounds:
        capgras::NotBuilt(0x140122AD6, "the sounds of the steps and the voice of animals and bosses, by which their motions call them");
        return true;

    default: return false;
    }
}

/** @brief The group, one of it or below 0 all, what they hear, and a value that goes with it. */
void CActorHasScript::TellGroup(Values Arguments)
{
    static constexpr size_t kWhich = 1;
    static constexpr size_t kMessage = 2;
    static constexpr size_t kDetails = 3;

    const int32_t Group = GetInt(Arguments, 0);
    const int32_t Which = GetInt(Arguments, kWhich);
    const ActorMessage Message = { GetInt(Arguments, kMessage), this, GetInt(Arguments, kDetails) };

    // Whoever hears of it may tell others in turn, or leave the group.
    std::vector<Handle> Told;

    for (size_t Index = 0; const CActor* const pOther = ScriptActors::GetInstance().Find(Group, Index); ++Index)
    {
        if (pOther != this && (Which < 0 || static_cast<size_t>(Which) == Index))
        {
            Told.push_back(pOther->GetHandle());
        }
    }

    for (const Handle& Other : Told)
    {
        if (CActor* const pOther = Find(Other))
        {
            pOther->HandleMessage(Message);
        }
    }
}

// ---- whom it is after ----------------------------------------------------------------------------------------------------------

/** @brief One of the two who can go along with the player. 0x140125200 and 0x1401251A0 (read): only if they are there. */
static CActorPartner* FindPartner(int32_t Who) noexcept
{
    static constexpr int32_t kKaine = 1;

    return CompanionMan::GetInstance().Find(Who == kKaine ? CompanionMan::Who::Kaine : CompanionMan::Who::Emil);
}

void CActorHasScript::ChooseTarget(int32_t Who, bool ByScriptNumber)
{
    static constexpr int32_t kPlayer = 0;
    static constexpr int32_t kLastPartner = 2;

    CActor* pChosen = nullptr;

    if (ByScriptNumber)
    {
        pChosen = ScriptActors::GetInstance().Find(Who);
    }
    else if (Who > kPlayer && Who <= kLastPartner)
    {
        pChosen = FindPartner(Who);
    }

    if (pChosen == nullptr)
    {
        pChosen = snow::PlayableManager::GetInstance().GetPlayer();
    }

    if (pChosen != nullptr)
    {
        m_Target = pChosen->GetHandle();
    }
}

int32_t CActorHasScript::GetWho(const CActor* pActor) noexcept
{
    static constexpr int32_t kPlayer = 0;
    static constexpr int32_t kKaine = 1;
    static constexpr int32_t kEmil = 2;
    static constexpr int32_t kSomebodyElse = 3;

    if (pActor == nullptr)
    {
        return kSomebodyElse;
    }

    const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pActor == pPlayer || (pPlayer != nullptr && pActor->GetMaster() == pPlayer))
    {
        return kPlayer;
    }

    return pActor == FindPartner(kKaine) ? kKaine : pActor == FindPartner(kEmil) ? kEmil : kSomebodyElse;
}

bool CActorHasScript::CallTargetNative(int32_t Number, Values Arguments)
{
    const auto* const pTarget = dynamic_cast<const CActorModelBase*>(FindTarget());
    const int32_t Axis = GetInt(Arguments, 0);

    switch (static_cast<TargetNative>(Number))
    {
    case TargetNative::GetPlayerNoise:
    {
        const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
        Push(Value(static_cast<float>(pPlayer != nullptr ? pPlayer->GetNoise() : 0)));
        return true;
    }

    // One of the three numbers of a place: of its feet, or of a part of its model.
    case TargetNative::GetPlace:
    {
        const CMatrix Place = pTarget != nullptr ? GetPlaceOf(*pTarget, GetInt(Arguments, 1)) : CMatrix();
        Push(Value(pTarget != nullptr ? GetAxis(Place.GetColumn(tp::K_MATH::kTranslationColumn), Axis) : 0.0f));
        return true;
    }

    case TargetNative::GetAngle:
        Push(Value(pTarget != nullptr ? GetAxis(GetAnglesYxz(pTarget->GetMatrix()), Axis) * kDegreesPerRadian : 0.0f));
        return true;

    // From its own feet to the middle of the other one.
    case TargetNative::GetDistance:
    {
        static constexpr int32_t kPlayer = 0;
        static constexpr int32_t kLastPartner = 2;

        const int32_t Who = GetInt(Arguments, 0);
        const CActor* const pOther = Who == kPlayer                       ? snow::PlayableManager::GetInstance().GetPlayer()
                                     : Who > kPlayer && Who <= kLastPartner ? static_cast<const CActor*>(FindPartner(Who))
                                                                          : pTarget;
        Push(Value(tp::K_MATH::GetLength((pOther != nullptr ? pOther->GetWaist() : CVector()) - GetPosition())));
        return true;
    }

    // Whether it goes faster than so many metres a second. Retail takes the way of its frame sixty times.
    case TargetNative::IsFaster:
    {
        const float Speed = pTarget != nullptr ? tp::K_MATH::GetLength(pTarget->GetVelocity()) : 0.0f;
        Push(ToValue(Speed >= GetFloat(Arguments, 0)));
        return true;
    }

    case TargetNative::GetDirection:
    case TargetNative::GetFlatDirection:
    {
        CVector Way = (pTarget != nullptr ? pTarget->GetWaist() : CVector()) - GetPosition();
        Way.m_Y = static_cast<TargetNative>(Number) == TargetNative::GetFlatDirection ? 0.0f : Way.m_Y;
        Push(Value(GetAxis(tp::K_MATH::HasLength(Way) ? tp::K_MATH::Normalize(Way) : CVector{ 0.0f, 0.0f, 1.0f }, Axis)));
        return true;
    }

    case TargetNative::Choose: ChooseTarget(GetInt(Arguments, 0), GetFloat(Arguments, 1) != 0.0f); return true;

    // Retail collects who is near and leaves the target alone if the nearest can be aimed at. Only behind living ones who cannot, a player
    // or partner that is hidden, it takes the next (0x140120C10, read). Nobody is like that here.
    case TargetNative::ChooseNearest: return true;

    case TargetNative::GetWho: Push(Value(static_cast<float>(GetWho(pTarget)))); return true;
    default: return false;
    }

}

// ---- the neck ------------------------------------------------------------------------------------------------------------------

bool CActorHasScript::CallNeckNative(int32_t Number, Values Arguments)
{
    static constexpr size_t kPart = 3; // after the place: from which part of the model it looks, below 0 the actor itself
    static constexpr size_t kRate = 2;

    HeadLook::Limits Limits = m_Neck.GetLimits();

    switch (static_cast<NeckNative>(Number))
    {
    case NeckNative::SetNeck:
        m_NeckBone = GetInt(Arguments, 0);
        m_NeckAxis = GetInt(Arguments, 1);
        return true;

    case NeckNative::ResetNeck: m_Neck.Reset(false); return true;

    case NeckNative::SetNeckLimits:
        Limits.m_Yaw = GetFloat(Arguments, 0) * kRadiansPerDegree;
        Limits.m_Pitch = GetFloat(Arguments, 1) * kRadiansPerDegree;
        m_Neck.SetLimits(Limits);
        return true;

    case NeckNative::SetNeckReach:
        Limits.m_YawReach = GetFloat(Arguments, 0) * kRadiansPerDegree;
        Limits.m_PitchReach = GetFloat(Arguments, 1) * kRadiansPerDegree;
        m_Neck.SetLimits(Limits);
        return true;

    // The least and the most that it turns in a sixtieth of a second, and its share of the way.
    case NeckNative::SetNeckSteps:
        m_Neck.SetYawSteps(GetFloat(Arguments, 0), GetFloat(Arguments, 1), GetFloat(Arguments, kRate));
        return true;

    case NeckNative::CanLookAt:
    {
        const CMatrix Place = GetInt(Arguments, kPart) < 0 ? GetMatrix() : GetPartPlace(GetInt(Arguments, kPart));
        Push(ToValue(m_Neck.IsWithinReach(GetVector(Arguments, 0), Place, GetFloat(Arguments, kPart + 1))));
        return true;
    }

    case NeckNative::LookAt:
    {
        const CMatrix Place = GetInt(Arguments, kPart) < 0 ? GetMatrix() : GetPartPlace(GetInt(Arguments, kPart));
        const auto Rank = static_cast<HeadLook::Priority>(GetInt(Arguments, kPart + 1));
        m_Neck.LookAt(GetVector(Arguments, 0), Rank, Place, GetFloat(Arguments, kPart + 2) == 1.0f);
        return true;
    }

    default: return false;
    }
}
