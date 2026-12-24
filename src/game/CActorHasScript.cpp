#include "game/CActorHasScript.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

#include "capgras/Log.h"
#include "game/CCamera.h"
#include "game/DropItems.h"
#include "game/PlaceMath.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "libtp/math/Frustum.h"
#include "libtp/math/VectorMath.h"

using Move = actor_state::Kind; // CActor has a Kind of its own
using actor_state::State;
using tagscript::Program;
using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::mot::MotionOrder;
using tp::mot::MotionPackages;

static constexpr float kWalkableNormal = 0.7101f; // a floor on which one can stand: in 0x140110760 and 0x140111D20 (read)

std::string CActorHasScript::GetProgramFile(std::string_view Name)
{
    std::string Path = "conv_resource/bullet/actor_script/" + std::string(Name) + "_binl";
    std::transform(Path.begin(), Path.end(), Path.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Path;
}

/** @brief The numbers at its end are what its program finds before it has set others: those of 0x140131640 (162, read). */
CActorHasScript::CActorHasScript(int32_t ChannelCount, size_t StackSize, int32_t StackStart)
    : CActorBodyBase(ChannelCount), TagScriptMachine(StackSize, StackStart)
{
    static constexpr CVector kWaist = { 0.0f, 0.4f, 0.0f }; // 0x140AE7370
    static constexpr float kRadius = 0.2f;
    static constexpr float kWeight = 55.0f; // kilograms

    m_Events.fill(Program::kNotFound);
    m_Timers.fill(kNoTimer);

    m_WaistOffset = kWaist;
    m_Radius = kRadius;
    m_HitRadius = kRadius;
    m_Weight = kWeight;

    // The player, until it is told of somebody else.
    if (const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        m_Target = pPlayer->GetHandle();
    }
}

void CActorHasScript::SetNumbers(const EnemyParam& New) noexcept
{
    static constexpr int32_t kBits = 32;

    m_Sheet = New;
    m_Numbers.Set(New, true);
    SetParameters(&m_Numbers);

    // The first column says what it is to the others, as the number of a bit.
    if (New.m_Unknown00 >= 0 && New.m_Unknown00 < kBits)
    {
        SetKind(1u << New.m_Unknown00);
    }
}

float CActorHasScript::GetLifeShare(void) const noexcept
{
    const int32_t Most = m_Numbers.GetMaxLife();

    return GetParameters() != nullptr && Most > 0 ? static_cast<float>(m_Numbers.GetLife()) / static_cast<float>(Most) : 1.0f;
}

// ---- its program ---------------------------------------------------------------------------------------------------------------

bool CActorHasScript::OpenScript(tp::fnd::SharedHandle<tp::res::ResourcePack> File, std::string_view Name)
{
    static constexpr std::array<const char*, static_cast<size_t>(Event::Count)> kEventNames = {
        "Draw",      "OnMessage",   "OnPreReceiveDamage",    "OnReceiveDamage", "OnHitGround",
        "OnHitWall", "OnHitObject", "OnHitObjectCheckRange", "OnHitAttack",     "OnScriptEventMode",
    };

    m_File = std::move(File);
    m_ProgramName = Name;

    if (!m_File || !m_File->IsReady() || m_File->GetFiles().empty())
    {
        capgras::Log("there is no program for %s", m_ProgramName.c_str());
        return false;
    }

    const tp::res::PackHeader::File& Content = m_File->GetFiles().front();
    const Program New = Program::Find({ Content.m_Document.Get(), Content.m_DocumentSize }, Name);

    if (!New.IsValid())
    {
        capgras::Log("the file of %s has no program of that name", m_ProgramName.c_str());
        return false;
    }

    for (size_t Index = 0; Index < m_Events.size(); ++Index)
    {
        m_Events[Index] = New.FindFunction(kEventNames[Index]);
    }

    Open(New);

    return true;
}

std::string_view CActorHasScript::GetText(const Value& Offset) const noexcept
{
    return GetProgram().GetText(static_cast<uint32_t>(Offset.GetFloat()));
}

Value CActorHasScript::Tell(Event Which, Values Told)
{
    const int32_t Function = m_Events[static_cast<size_t>(Which)];

    return Call(Function, Told.first(std::min(Told.size(), GetProgram().GetArgumentCount(Function))));
}

int32_t CActorHasScript::HandleMessage(const ActorMessage& Message)
{
    static constexpr int32_t kBodySymbol = 8; // of the marker over what a dead animal leaves

    // A scene leads it: 0x140112740 puts StateEvent in at once, in which nothing of its own happens.
    if (Message.m_Number == ActorMessage::kSceneBegins || (Message.m_Number == ActorMessage::kSceneIsOver && m_State.m_Kind == Move::Event))
    {
        m_NextState = State{ .m_Kind = Message.m_Number == ActorMessage::kSceneBegins ? Move::Event : Move::None };
        EnterState();
    }

    // The player wants what it leaves: then it does not go before they have it.
    if (Message.m_Number == ActorMessage::kUsed && Message.m_Value == kBodySymbol)
    {
        m_DeadSeconds = 0.0f;
        DropItems::GetInstance().Use(*this);

        return 0;
    }

    const Value Told[] = { Value(static_cast<float>(Message.m_Number)), Value(static_cast<float>(Message.m_Value)) };

    return static_cast<int32_t>(Tell(Event::Message, Told).GetFloat());
}

int32_t CActorHasScript::HandleScriptMessage(int32_t Number, int32_t Details)
{
    const Value Told[] = { Value(static_cast<float>(Number)), Value(static_cast<float>(Details)) };
    Tell(Event::Message, Told);

    return CActorBodyBase::HandleScriptMessage(Number, Details);
}

void CActorHasScript::DoForScript(const snow::ScriptAction& Action)
{
    using ActionKind = snow::ScriptAction::Kind;

    static constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;

    // The number of the motion by which the programs know it.
    int32_t Motion = 0;

    if (Action.m_Kind == ActionKind::PlayMotion && GetMotion().IsCreated())
    {
        const int32_t Named = GetMotion().Find(Action.m_Motion);

        while (Named != MotionPackages::kNoMotion && !GetMotionName(Motion).empty() && FindMotion(Motion) != Named)
        {
            ++Motion;
        }
    }

    m_OnScriptDone = Action.m_OnDone;

    const int32_t Count = Action.m_Kind == ActionKind::PlayMotion ? Action.m_Count : static_cast<int32_t>(Action.m_bRuns);
    const Value Told[] = {
        Value(static_cast<float>(Action.m_Kind)),
        Value(static_cast<float>(Count)),
        Value(Action.m_Kind == ActionKind::Look ? Action.m_Yaw * kDegreesPerRadian : Action.m_StartFrame),
        Value(Action.m_Goal.m_X),
        Value(Action.m_Goal.m_Y),
        Value(Action.m_Goal.m_Z),
        Value(static_cast<float>(Motion)),
    };
    Tell(Event::ScriptMode, Told);
}

void CActorHasScript::OnRemove(void)
{
    if (!m_bHasProgramEnded)
    {
        m_bHasProgramEnded = true;
        RunEnd();
        Call("OnDestroy");
    }

    CActorBodyBase::OnRemove();
}

// ---- a frame -------------------------------------------------------------------------------------------------------------------

/** @brief 155: 0x140131A30 (read): the movement for which the program has asked begins, and its time goes on. */
bool CActorHasScript::ExecuteSecond(float Seconds)
{
    EnterState();
    m_State.m_Seconds += Seconds;

    return CActorBodyBase::ExecuteSecond(Seconds);
}

/**
 * @brief 156: 0x140110760 (read), but for the ways on a navigation map, functions that go with a motion, and the list of enemies that make
 * a fight.
 */
bool CActorHasScript::ExecuteThird(float Seconds)
{
    if (m_State.m_Kind == Move::Event)
    {
        return CActorBodyBase::ExecuteThird(Seconds);
    }

    if (m_bLiesDead)
    {
        LieDead();

        return CActorBodyBase::ExecuteThird(Seconds);
    }

    static constexpr float kFramesPerSecond = 60.0f;

    const float Frames = m_Frames + Seconds * kFramesPerSecond;
    m_NewFrames = static_cast<uint32_t>(Frames) - static_cast<uint32_t>(m_Frames);
    m_Frames = Frames;

    if (m_bLooksOut)
    {
        LookOut(Seconds);
    }

    m_UnseenSeconds += m_bSeesTarget ? 0.0f : Seconds;

    // Whatever moves it, the program or its movement, becomes its way, and it goes that later with the others.
    const CVector Before = GetPosition();
    Step(Seconds);
    ExecuteState(Seconds);

    const CVector Way = GetPosition() + GetWay() - Before;

    if (tp::K_MATH::HasLength(Way))
    {
        SetWay(Way);
    }

    m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Before);
    m_Matrix = tp::K_MATH::RemoveScale(m_Matrix);

    for (float& Timer : m_Timers)
    {
        Timer += Seconds;
    }

    if (m_bIsGone)
    {
        return false;
    }

    // The end of 0x140130CD0: who is dead goes after a while, when nobody sees it.
    static constexpr float kLongestDead = 10.0f;

    if (!IsAlive())
    {
        m_DeadSeconds += Seconds;

        if (m_DeadSeconds > kLongestDead && !IsInPicture())
        {
            return false;
        }
    }

    return CActorBodyBase::ExecuteThird(Seconds);
}

/** @brief 121: 0x1400E15A0 (read): whether the camera sees the ball round it. */
bool CActorHasScript::IsInPicture(void) const noexcept
{
    static constexpr float kSize = 1.0f; // +0x14B8
    static constexpr float kAspect = 16.0f / 9.0f;

    const CameraState& Picture = CameraManager::GetInstance().GetState();

    return tp::K_MATH::ToView(tp::K_MATH::Inverse(Picture.m_View), tp::K_MATH::MakeFrustum(Picture.GetProjection(kAspect)))
        .HasSphere(GetWaist(), kSize);
}

/** @brief 160: 0x140110640 (read). */
void CActorHasScript::Draw(void)
{
    if (!m_bLiesDead)
    {
        Tell(Event::Draw, {});
    }

    CActorBodyBase::Draw();
}

/** @brief 255: 0x140111070 (read). */
void CActorHasScript::AdjustPose(float Seconds)
{
    static constexpr int32_t kAboutY = 1; // else about x

    if (m_NeckBone < 0 || m_bLiesDead)
    {
        return;
    }

    m_Neck.Update(Seconds);

    if (CMatrix* const pNeck = GetMotion().ChangeLocalMatrix(m_NeckBone))
    {
        const CMatrix Down = *pNeck * tp::K_MATH::MakeRotationZ(m_Neck.GetPitch());
        *pNeck = m_NeckAxis == kAboutY ? Down * tp::K_MATH::MakeRotationY(-m_Neck.GetYaw())
                                       : Down * tp::K_MATH::MakeRotationX(m_Neck.GetYaw());
    }
}

// ---- how it moves --------------------------------------------------------------------------------------------------------------

/** @brief 0x140131C60 for a motion that plays once, 0x140131AE0 for all others that have one (read). */
void CActorHasScript::EnterState(void)
{
    if (!m_NextState)
    {
        return;
    }

    m_State = *std::exchange(m_NextState, std::nullopt);

    if (!m_State.HasMotion() || m_State.m_Motion < 0)
    {
        return;
    }

    m_LastMotion = m_State.m_Motion;

    const bool IsOnce = m_State.m_Kind == Move::Reaction;
    const int32_t Motion = FindMotion(m_State.m_Motion);
    Play(0, Motion, !IsOnce, IsOnce ? MotionOrder::Start::Anew : MotionOrder::Start::GoOn, m_State.m_BlendSeconds, m_State.m_MotionSpeed,
         m_State.m_StartFrame);

    if (m_State.m_EndFrame < 0.0f)
    {
        m_State.m_EndFrame += static_cast<float>(GetFrameCount(Motion));
    }
}

/** @brief The part of 0x140110760 that moves it: 0x140130CD0 with the second of the state's three steps (read). */
void CActorHasScript::ExecuteState(float Seconds)
{
    switch (m_State.m_Kind)
    {
    case Move::Reaction:
    case Move::ReactionLoop:
        MoveByMotion();
        break;

    // 0x140132180 (read): as fast as the motion goes, but along the line.
    case Move::MainMove:
        if (GetMotion().IsCreated())
        {
            const float Step =
                tp::K_MATH::GetLength(GetMotion().GetRootStep(0).GetColumn(tp::K_MATH::kTranslationColumn)) * GetModelScale().m_Z;
            m_State.m_Way.m_Speed = Seconds > 0.0f ? Step / Seconds : 0.0f;

            const CVector Position = GetPosition();
            CMatrix Next = actor_state::StepAlong(m_Matrix, m_State.m_Way, Seconds);

            if (m_State.m_bGoesAhead)
            {
                SetWay(Next.GetColumn(tp::K_MATH::kTranslationColumn) - Position);
            }

            Next.SetColumn(tp::K_MATH::kTranslationColumn, Position);
            m_Matrix = Next;
        }
        break;

    default: break;
    }

    StandOnGround(Seconds);
}

/** @brief The motion takes it along, and turns it. 0x140132310 (read). */
void CActorHasScript::MoveByMotion(void)
{
    if (!GetMotion().IsCreated())
    {
        return;
    }

    const CMatrix Went = GetMotion().GetRootStep(0);
    const CVector Ahead = Went.GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Position = GetPosition();
    m_Matrix = tp::K_MATH::MakeRotationY(std::atan2(Ahead.m_X, Ahead.m_Z)) * m_Matrix;
    m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Position);

    if (m_State.m_bGoesAhead)
    {
        SetWay(Went.GetColumn(tp::K_MATH::kTranslationColumn) * GetModelScale().m_Z);
    }
}

/** @brief The same way ahead as before, as far as that is possible with this up. In 0x140130CD0 (read) and 0x140127000 (read). */
static CMatrix StandUpon(const CMatrix& Place, const CVector& Up) noexcept
{
    static constexpr CVector kNoSide = { 0.0f, 1.0f, 0.0f }; // 0x140D4F0E0

    const CVector Normal = tp::K_MATH::Normalize(Up);
    const CVector Side = tp::K_MATH::Cross(Normal, tp::K_MATH::Normalize(Place.GetColumn(tp::K_MATH::kForwardColumn)));
    const CVector Left = tp::K_MATH::HasLength(Side) ? tp::K_MATH::Normalize(Side) : kNoSide;

    return LookAlong(tp::K_MATH::Cross(Left, Normal), Normal, Place.GetColumn(tp::K_MATH::kTranslationColumn));
}

void CActorHasScript::StandOnGround(float Seconds)
{
    static constexpr float kRate = 10.0f; // of the way in a second
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

    const float Share = std::clamp(Seconds * kRate, 0.0f, 1.0f);
    const CVector OwnUp = m_Matrix.GetColumn(tp::K_MATH::kUpColumn);

    switch (m_Stance)
    {
    case Stance::Upright: m_Matrix = actor_state::Blend(m_Matrix, StandUpon(m_Matrix, kUp), Share); break;

    case Stance::OnSurface:
    {
        static constexpr float kAbove = 0.4f; // 0x140AD78F0
        static constexpr float kReach = 2.9f;
        static constexpr uint32_t kGroups =
            ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);

        const CVector From = GetPosition() + OwnUp * kAbove;
        const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(From, From - OwnUp * kReach, kGroups);

        if (Hit.m_bHit)
        {
            CMatrix Goal = StandUpon(m_Matrix, Hit.m_Normal);
            Goal.SetColumn(tp::K_MATH::kTranslationColumn, Hit.m_Point + OwnUp * m_SurfaceOffset);
            m_Matrix = actor_state::Blend(m_Matrix, Goal, Share);

            m_FloorPoint = Hit.m_Point + OwnUp * m_SurfaceOffset;
            m_FloorNormal = Hit.m_Normal;
            m_FloorDistance = tp::K_MATH::GetLength(Hit.m_Point - GetPosition());
        }
        break;
    }

    case Stance::AlongFloor:
        if (GetFloor().m_bHit)
        {
            const CMatrix Lying = actor_state::Blend(m_Matrix, StandUpon(m_Matrix, GetFloor().m_Normal), Share);
            const CVector Position = GetPosition();

            // It never leans to the side, and not too steeply.
            CVector Angles = GetAnglesYxz(LookAlong(Lying.GetColumn(tp::K_MATH::kForwardColumn), kUp, Position));
            Angles.m_X = std::clamp(Angles.m_X, -m_SteepestPitch, m_SteepestPitch);
            Angles.m_Z = 0.0f;
            m_Matrix = MakePlaceYxz(Position, Angles);
        }
        break;

    case Stance::OnBone: capgras::NotBuilt(0x140130CD0, "animals and bosses that lie as one of their bones does"); break;
    default: break;
    }
}

// ---- what it sees --------------------------------------------------------------------------------------------------------------

/** @brief Each of the things for which it looks has its turn in every sixteenth frame. */
bool CActorHasScript::IsTurn(uint32_t Offset) const noexcept
{
    static constexpr uint32_t kTurns = 16;

    // The turns that have come since the last frame, which may be none.
    const uint32_t SinceMine = (static_cast<uint32_t>(m_Frames) - GetNumber() - Offset) % kTurns;

    return SinceMine < m_NewFrames;
}

void CActorHasScript::LookOut(float Seconds)
{
    static constexpr uint32_t kFloorTurn = 1;
    static constexpr uint32_t kTargetTurn = 3; // 2 is for the navigation map (+0x14C00, 0x1400E9AD0), by which no program goes

    if (IsTurn(kFloorTurn))
    {
        m_bHasFloorAhead = LooksForFloorAhead(Seconds);
    }

    if (IsTurn(kTargetTurn))
    {
        LookForTarget();
    }
}

/** @brief Whether there is ground where it will be soon, or a little ahead. Retail counts 15 of its frames; ours a quarter of a second. */
bool CActorHasScript::LooksForFloorAhead(float Seconds) const
{
    static constexpr float kAheadSeconds = 15.0f / 60.0f;

    const CVector Way = GetMotion().IsCreated() ? GetMotion().GetRootStep(0).GetColumn(tp::K_MATH::kTranslationColumn) : CVector();
    const float Step = tp::K_MATH::GetLength(Way) * GetModelScale().m_Z;
    const float Soon = Seconds > 0.0f ? Step / Seconds * kAheadSeconds : 0.0f;
    const float Distance = std::max(m_FloorAheadDistance, Soon);
    const float Height = std::max(m_FloorAheadHeight, Soon);

    const CVector Ahead = (m_Matrix * tp::K_MATH::MakeRotationY(m_FloorAheadAngle)).GetColumn(tp::K_MATH::kForwardColumn);
    const CVector From = GetPosition() + Ahead * Distance + CVector{ 0.0f, Height, 0.0f };
    const CollisionHit Hit =
        CollisionWorld::GetInstance().CheckLine(From, From - CVector{ 0.0f, 2.0f * Height, 0.0f }, ToMask(CollisionGroup::Floor));

    return Hit.m_bHit && Hit.m_Normal.m_Y >= kWalkableNormal;
}

/**
 * @brief Its target, which it sees from its middle: near it on all sides, else only ahead. What hides the target changes nothing, as in
 * retail: it still counts as seen if it was before.
 */
void CActorHasScript::LookForTarget(void)
{
    static constexpr float kFurthest = 30.0f;
    static constexpr CVector kOverWaist = { 0.0f, 0.5f, 0.0f }; // 0x140AE2CA0
    static constexpr float kNear = 5.0f;                        // +0x167A8
    static constexpr float kLeastFacing = -0.7101f;             // +0x167A4
    static constexpr uint32_t kHiding = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall);

    const CActor* const pTarget = FindTarget();

    if (pTarget == nullptr || !pTarget->IsAlive())
    {
        return;
    }

    const CVector From = GetWaist();
    const CVector Way = pTarget->GetWaist() + kOverWaist - From;
    const float Distance = tp::K_MATH::GetLength(Way);

    if (Distance > kFurthest || CollisionWorld::GetInstance().CheckLine(From, From + Way, kHiding).m_bHit)
    {
        return;
    }

    const float Facing = tp::K_MATH::DotProduct(tp::K_MATH::Normalize(Way), m_Matrix.GetColumn(tp::K_MATH::kForwardColumn));
    m_bSeesTarget = Distance <= kNear || Facing >= kLeastFacing;
    m_UnseenSeconds = m_bSeesTarget ? 0.0f : m_UnseenSeconds;
}

float CActorHasScript::GetYawTo(const CVector& Direction) const noexcept
{
    const CMatrix Seen = tp::K_MATH::Inverse(m_Matrix) * LookAlong(Direction, { 0.0f, 1.0f, 0.0f }, GetPosition());

    return GetAnglesYxz(Seen).m_Y;
}

float CActorHasScript::GetPitchTo(const CVector& Direction) const noexcept
{
    const CMatrix Seen = tp::K_MATH::Inverse(m_Matrix) * LookAlong(Direction, { 0.0f, 1.0f, 0.0f }, GetPosition());

    return GetAnglesYxz(Seen).m_X;
}

// ---- motions -------------------------------------------------------------------------------------------------------------------

/** @brief 0x140127110 (read). */
int32_t CActorHasScript::FindMotion(int32_t Number) const
{
    const std::string_view Name = GetMotionName(Number);

    return Name.empty() || !GetMotion().IsCreated() ? MotionPackages::kNoMotion : GetMotion().Find(Name);
}

int32_t CActorHasScript::GetFrameCount(int32_t Motion) const
{
    const tp::mot::Cmf Data = GetMotion().GetMotions().Get(Motion);

    return Data.IsValid() ? Data.GetFrameCount() : 0;
}

/** @brief 0x1400E5920 (read). */
float CActorHasScript::GetFrame(int32_t Channel) const noexcept
{
    const tp::mot::MotionChannel* const pChannel = GetMotion().IsCreated() ? GetMotion().GetChannel(Channel) : nullptr;
    const tp::mot::MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr ? pPlayer->GetFrame() : 0.0f;
}

/** @brief A frame below 0 is one before the end if the motion goes backwards, else the same part of the motion as in the last one. */
float CActorHasScript::GetStartFrame(int32_t Motion, float Wanted, float Speed) const
{
    if (Wanted >= 0.0f)
    {
        return Wanted;
    }

    const auto Count = static_cast<float>(GetFrameCount(Motion));

    if (Speed < 0.0f)
    {
        return Count + Wanted;
    }

    const tp::mot::MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const int32_t Last = pChannel != nullptr && pChannel->GetCurrent() != nullptr ? pChannel->GetCurrentData().GetFrameCount() : 0;

    return Last > 0 ? GetFrame(0) / static_cast<float>(Last) * Count : 0.0f;
}

/** @brief 0x1401592F0 with 0x1400FAE90 (read). */
bool CActorHasScript::Play(int32_t Channel, int32_t Motion, bool Loops, MotionOrder::Start Start, float BlendSeconds, float Speed,
                           float Frame)
{
    if (Motion == MotionPackages::kNoMotion)
    {
        return false;
    }

    MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Loops;
    Order.m_Start = Start;
    Order.m_BlendTime = BlendSeconds;
    Order.m_Speed = Speed;
    Order.m_Frame = GetStartFrame(Motion, Frame, Speed);

    return CActorBodyBase::Play(Channel, Order);
}
