#include <algorithm>
#include <cstdint>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/CActorHasScript.h"
#include "game/GameRandom.h"

// The game's functions that the programs of animals and bosses call. The programs know only their numbers, so all names here are ours;
// what each does is read at the address with it. Numbers are floats, and a text is its place in the program's file.

using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

/** @brief Those of 0x1401277A0, by number. */
enum class ProgramNative : int32_t
{
    SetPreReceiveDamage = -36, // 0x140127AD0
    ChangeState = -28,         // 0x1401285A9
    SetHitGround = -24,        // 0x140127B6F
    SetEnd = -21,              // 0x140127C43
    SetMessage = -19,          // 0x140127A66
    SetReceiveDamage = -17,    // 0x140127B05
    SetHitWall = -16,          // 0x140127B3A
    SetHitObject = -15,        // 0x140127BA4
    SetHitObjectInRange = -14, // 0x140127C0E
    SetDraw = -5,              // 0x1401286CD
    GetMovementValue = -4,     // 0x140128702
    SetMovementValue = -3,     // 0x14012874E
    ChangeMovement = -2,       // 0x140128C91
    Wait = 23,                 // 0x140129282
    GetRandom = 24,            // 0x140129293
    GetTargetPlace = 88,       // 0x14012CB73
    PlayMotion = 148,          // 0x14012EC1A
};

/** @brief Those of 0x14011A440. */
enum class ActorNative : int32_t
{
    SetBodyOffset = 161,    // 0x14011A676
    SetRadius = 163,        // 0x14011A6B8
    SetWeight = 175,        // 0x14011A79B
    GetWeight = 176,        // 0x14011A7AC
    LookForTarget = 179,    // 0x14011A7D9
    SetFlag_maybe = 199,    // 0x14011AAAC, +0x1552B
    GetTimer = 247,         // 0x14011C4C1
    SetTimer = 248,         // 0x14011C4FD
    SetStance = 249,        // 0x14011C521
    FindBone = 326,         // 0x14011F6B8
    SetNeck = 380,          // 0x1401217CF
    ResetNeck = 381,        // 0x1401217F2
    SetNeckLimits = 382,    // 0x140121807
    SetNeckReach = 383,     // 0x140121845
    CanLookAt = 384,        // 0x140121889
    LookAt = 385,           // 0x14012192D
    GetSightDistance = 388, // 0x140121A1A
    GetSightAngle = 389,    // 0x140121A3B
    EndScriptAction = 390,  // 0x140121A5C
};

/** @brief A value that the program did not give counts as 0. */
static float GetFloat(std::span<const Value> Arguments, size_t Index) noexcept
{
    return Index < Arguments.size() ? Arguments[Index].GetFloat() : 0.0f;
}

static int32_t GetInt(std::span<const Value> Arguments, size_t Index) noexcept
{
    return static_cast<int32_t>(GetFloat(Arguments, Index));
}

static CVector GetVector(std::span<const Value> Arguments, size_t Index) noexcept
{
    return { GetFloat(Arguments, Index), GetFloat(Arguments, Index + 1), GetFloat(Arguments, Index + 2) };
}

bool CActorHasScript::CallNative(uint32_t Number, std::span<const Value> Arguments)
{
    const auto Signed = static_cast<int32_t>(Number);
    bool LetsGo = false;

    if (!CallProgramNative(Signed, Arguments, LetsGo) && !CallActorNative(Signed, Arguments) && !CallNeckNative(Signed, Arguments))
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

void CActorHasScript::SetEvent(Event Which, const Value& Name)
{
    m_Events[static_cast<size_t>(Which)] = GetProgram().FindFunction(GetText(Name));
}

bool CActorHasScript::CallProgramNative(int32_t Number, std::span<const Value> Arguments, bool& LetsGo)
{
    const Value First = Arguments.empty() ? Value() : Arguments.front();

    switch (static_cast<ProgramNative>(Number))
    {
    case ProgramNative::SetPreReceiveDamage: SetEvent(Event::PreReceiveDamage, First); return true;
    case ProgramNative::SetHitGround: SetEvent(Event::HitGround, First); return true;
    case ProgramNative::SetMessage: SetEvent(Event::Message, First); return true;
    case ProgramNative::SetReceiveDamage: SetEvent(Event::ReceiveDamage, First); return true;
    case ProgramNative::SetHitWall: SetEvent(Event::HitWall, First); return true;
    case ProgramNative::SetHitObject: SetEvent(Event::HitObject, First); return true;
    case ProgramNative::SetHitObjectInRange: SetEvent(Event::HitObjectInRange, First); return true;
    case ProgramNative::SetDraw: SetEvent(Event::Draw, First); return true;
    case ProgramNative::SetEnd: SetEnd(GetProgram().FindFunction(GetText(First))); return true;

    case ProgramNative::ChangeState:
        ChangeState(Arguments);
        LetsGo = true;
        return true;

    case ProgramNative::ChangeMovement:
        ChangeMovement(Arguments);
        LetsGo = true;
        return true;

    case ProgramNative::GetMovementValue: Push(Value(GetMovementValue(GetText(First)))); return true;
    case ProgramNative::SetMovementValue: SetMovementValue(GetText(First), GetFloat(Arguments, 1)); return true;

    case ProgramNative::Wait:
        Wait(First.GetFloat());
        LetsGo = true;
        return true;

    // A middle, and how far from it at most.
    case ProgramNative::GetRandom:
        Push(Value(First.GetFloat() + GameRandom::GetFloat(-GetFloat(Arguments, 1), GetFloat(Arguments, 1))));
        return true;

    // One of the three numbers of a place: of its feet, or of a part of its model.
    case ProgramNative::GetTargetPlace:
    {
        static constexpr int32_t kFeet = -1;

        const auto* const pTarget = dynamic_cast<const CActorModelBase*>(GetTarget());
        const int32_t Part = GetInt(Arguments, 1);
        const CMatrix Place = pTarget == nullptr ? CMatrix() : Part == kFeet ? pTarget->GetMatrix() : pTarget->GetPartPlace(Part);
        const CVector Position = pTarget != nullptr ? Place.GetColumn(tp::K_MATH::kTranslationColumn) : CVector();
        const int32_t Axis = GetInt(Arguments, 0);
        Push(Value(Axis == 0 ? Position.m_X : Axis == 1 ? Position.m_Y : Axis == 2 ? Position.m_Z : 0.0f));
        return true;
    }

    case ProgramNative::PlayMotion: PlayMotion(Arguments); return true;
    default: return false;
    }
}

/** @brief The function for each step, the one that runs, and what that one is given. */
void CActorHasScript::ChangeState(std::span<const Value> Arguments)
{
    static constexpr size_t kNames = 2;

    if (Arguments.size() < kNames)
    {
        return;
    }

    Change(GetProgram().FindFunction(GetText(Arguments[0])), GetProgram().FindFunction(GetText(Arguments[1])), Arguments.subspan(kNames));
}

// ---- movement ------------------------------------------------------------------------------------------------------------------

/** @brief Which, and then the motion by its number, its last frame, the seconds of the change, its first frame and its speed. */
void CActorHasScript::ChangeMovement(std::span<const Value> Arguments)
{
    Movement New;
    New.m_Kind = static_cast<Movement::Kind>(GetInt(Arguments, 0));
    New.m_Motion = GetInt(Arguments, 1);
    New.m_EndFrame = GetFloat(Arguments, 2);
    New.m_BlendSeconds = GetFloat(Arguments, 3);
    New.m_StartFrame = GetFloat(Arguments, 4);
    New.m_Speed = GetFloat(Arguments, 5);

    const int32_t Motion = FindMotion(New.m_Motion);

    switch (New.m_Kind)
    {
    case Movement::Kind::None: break;

    case Movement::Kind::Reaction: // 0x140131C60 (read)
        Play(Motion, false, tp::mot::MotionOrder::Start::Anew, New.m_BlendSeconds, New.m_Speed, New.m_StartFrame);

        if (New.m_EndFrame < 0.0f)
        {
            New.m_EndFrame += static_cast<float>(GetFrameCount(Motion));
        }
        break;

    case Movement::Kind::ReactionLoop: // 0x140131AE0 (read)
        Play(Motion, true, tp::mot::MotionOrder::Start::GoOn, New.m_BlendSeconds, New.m_Speed, New.m_StartFrame);
        break;

    default:
        capgras::NotBuilt(0x140128C91, "animals and bosses that walk, jump and fly: they stay where they are");
        return;
    }

    m_Movement = New;
}

/** @brief 0x1400E71A0 (read). */
void CActorHasScript::SetMovementValue(std::string_view Name, float New) noexcept
{
    if (Name == "time")
    {
        m_Movement.m_Seconds = New;
    }
    else if (Name == "iudp")
    {
        m_Movement.m_bGoesAhead = New != 0.0f;
    }
    else if (Name == "ifly")
    {
        m_Movement.m_bFlies = New != 0.0f;
    }
}

/** @brief 0x14012F490 for a motion that plays once, 0x1400E6250 for one in a loop, and 0x1400E6090 for all (read). */
float CActorHasScript::GetMovementValue(std::string_view Name) const
{
    const bool IsOnce = m_Movement.m_Kind == Movement::Kind::Reaction;
    const float ToGo = m_Movement.m_Speed >= 0.0f ? m_Movement.m_EndFrame - GetFrame() : GetFrame() - m_Movement.m_EndFrame;

    if (Name == "time")
    {
        return m_Movement.m_Seconds;
    }

    // Whether something else may come: a loop has no end that it would have to wait for.
    if (Name == "imed")
    {
        return m_Movement.m_Kind == Movement::Kind::ReactionLoop || (IsOnce && ToGo <= 0.0f) ? 1.0f : 0.0f;
    }

    if (Name == "glfm" && IsOnce)
    {
        return ToGo;
    }

    if (Name == "iudp")
    {
        return m_Movement.m_bGoesAhead ? 1.0f : 0.0f;
    }

    return Name == "ifly" && m_Movement.m_bFlies ? 1.0f : 0.0f;
}

/** @brief The motion, the seconds of the change, whether it loops, how it starts, its speed, its first frame and the channel. */
void CActorHasScript::PlayMotion(std::span<const Value> Arguments)
{
    static constexpr int32_t kStarts = 5; // of MotionOrder

    const int32_t Number = GetInt(Arguments, 0);
    const int32_t Motion = FindMotion(Number);

    if (Number < 0 || GetInt(Arguments, 6) != 0)
    {
        capgras::NotBuilt(0x14012EC1A, "a second motion over the first of an animal or boss, and stopping one");
        return;
    }

    if (m_Movement.m_Kind == Movement::Kind::None || Motion == tp::mot::MotionPackages::kNoMotion)
    {
        return;
    }

    m_Movement.m_Motion = Number;

    const auto Start = static_cast<tp::mot::MotionOrder::Start>(std::clamp(GetInt(Arguments, 3), 0, kStarts - 1));
    const float Frame = GetStartFrame(Motion, GetFloat(Arguments, 5), 1.0f);
    Play(Motion, GetFloat(Arguments, 2) != 0.0f, Start, GetFloat(Arguments, 1), GetFloat(Arguments, 4), Frame);
}

// ---- the actor -----------------------------------------------------------------------------------------------------------------

bool CActorHasScript::CallActorNative(int32_t Number, std::span<const Value> Arguments)
{
    static constexpr float kNoTimer = 10000.0f; // 0x140AE4F4C

    const int32_t Index = GetInt(Arguments, 0);
    const bool IsTimer = Index >= 0 && static_cast<size_t>(Index) < kTimers;

    switch (static_cast<ActorNative>(Number))
    {
    case ActorNative::SetBodyOffset: m_WaistOffset = GetVector(Arguments, 0); return true;
    case ActorNative::SetRadius: m_Radius = GetFloat(Arguments, 0); return true;
    case ActorNative::SetWeight: m_Weight = GetFloat(Arguments, 0); return true;
    case ActorNative::GetWeight: Push(Value(m_Weight)); return true;

    case ActorNative::LookForTarget:
        if (GetFloat(Arguments, 0) != 0.0f)
        {
            capgras::NotBuilt(0x140110760, "whether an animal or boss sees its target");
        }
        return true;

    case ActorNative::SetFlag_maybe: return true; // what asks for it was not read; the cat only switches it off
    case ActorNative::GetTimer: Push(Value(IsTimer ? m_Timers[static_cast<size_t>(Index)] : kNoTimer)); return true;

    case ActorNative::SetTimer:
        if (IsTimer)
        {
            m_Timers[static_cast<size_t>(Index)] = GetFloat(Arguments, 1);
        }
        return true;

    case ActorNative::SetStance: m_Stance = Index; return true;

    case ActorNative::FindBone:
        Push(Value(static_cast<float>(Arguments.empty() ? -1 : CActorModelBase::FindBone(std::string(GetText(Arguments[0])).c_str()))));
        return true;

    case ActorNative::GetSightDistance: Push(Value(m_SightDistance)); return true;
    case ActorNative::GetSightAngle: Push(Value(m_SightAngle)); return true;

    case ActorNative::EndScriptAction:
        if (const std::function<void(void)> OnDone = std::exchange(m_OnScriptDone, nullptr))
        {
            OnDone();
        }
        return true;

    default: return false;
    }
}

bool CActorHasScript::CallNeckNative(int32_t Number, std::span<const Value> Arguments)
{
    static constexpr size_t kPart = 3; // after the place: from which part of the model it looks, below 0 the actor itself

    HeadLook::Limits Limits = m_Neck.GetLimits();

    switch (static_cast<ActorNative>(Number))
    {
    case ActorNative::SetNeck:
        m_NeckBone = GetInt(Arguments, 0);
        m_NeckAxis = GetInt(Arguments, 1);
        return true;

    case ActorNative::ResetNeck: m_Neck.Reset(false); return true;

    case ActorNative::SetNeckLimits:
        Limits.m_Yaw = GetFloat(Arguments, 0) * kRadiansPerDegree;
        Limits.m_Pitch = GetFloat(Arguments, 1) * kRadiansPerDegree;
        m_Neck.SetLimits(Limits);
        return true;

    case ActorNative::SetNeckReach:
        Limits.m_YawReach = GetFloat(Arguments, 0) * kRadiansPerDegree;
        Limits.m_PitchReach = GetFloat(Arguments, 1) * kRadiansPerDegree;
        m_Neck.SetLimits(Limits);
        return true;

    case ActorNative::CanLookAt:
    {
        const CMatrix Place = GetInt(Arguments, kPart) < 0 ? GetMatrix() : GetPartPlace(GetInt(Arguments, kPart));
        Push(Value(m_Neck.IsWithinReach(GetVector(Arguments, 0), Place, GetFloat(Arguments, kPart + 1)) ? 1.0f : 0.0f));
        return true;
    }

    case ActorNative::LookAt:
    {
        const CMatrix Place = GetInt(Arguments, kPart) < 0 ? GetMatrix() : GetPartPlace(GetInt(Arguments, kPart));
        const auto Rank = static_cast<HeadLook::Priority>(GetInt(Arguments, kPart + 1));
        m_Neck.LookAt(GetVector(Arguments, 0), Rank, Place, GetFloat(Arguments, kPart + 2) == 1.0f);
        return true;
    }

    default: return false;
    }
}
