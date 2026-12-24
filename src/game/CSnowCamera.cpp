#include "game/CSnowCamera.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <span>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/BuddyTurn.h"
#include "game/CollisionWorld.h"
#include "libtp/xon/ResXon.h"

using namespace tp::K_MATH;

static constexpr const char* kParamPack = "param/camera/game_camera_param";
static constexpr const char* kParamFile = "game_camera_param.bxon";
static constexpr const char* kBaseRecord = "snow_camera_base";
static constexpr const char* kBoyRecord = "boy_camera_base";
static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kTurn = 2.0f * kPi;
static constexpr float kRadiansPerDegree = kPi / 180.0f;
static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kSceneDistance = 6.0f; // what every scene begins with: 0x14070E8E0 and 0x14070ECE0 (read)
static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

/** @brief The layers that are built, of those that retail has. The others belong to fights, weapons, actions and scripts. */
enum DistanceLayer : size_t
{
    Distance_Scene = 0,
    Distance_Stage = 1,
    Distance_Turning = 4,
    Distance_Action = 5,
    Distance_Door = 11,
};

enum ViewLayer : size_t
{
    View_Scene = 0,
    View_Turning = 2,
    View_Action = 3,
};

enum OffsetLayer : size_t
{
    Offset_Scene = 0,
    Offset_Stage = 1,
    Offset_Action = 2,
};

static constexpr size_t kRateOfAction = 1; // the layer of the two rates

static float WrapAngle(float Angle) noexcept { return std::remainder(Angle, kTurn); }

/** @brief Where a value is between two others: 0 to 1. 0x140621DF0 (read). */
static float GetPart(float Value, float From, float To) noexcept
{
    return From == To ? 1.0f : (std::clamp(Value, From, To) - From) / (To - From);
}

/** @brief What the step of an option means. */
static float GetOption(const float (&Table)[CameraOptionTables::kSteps], int32_t Step) noexcept
{
    return Table[std::clamp(Step - 1, 0, CameraOptionTables::kSteps - 1)];
}

/** @brief The numbers that a record sets, over those that are there. 0x140644B10 (read): some are whole numbers, which are -10000, too. */
static void TakeOver(const CameraStage& From, CameraStage& Into) noexcept
{
    static constexpr size_t kNumbers = sizeof(CameraStage) / sizeof(float);
    static constexpr int32_t kNotSetWhole = -10000;

    const auto* const pFrom = reinterpret_cast<const uint8_t*>(&From);
    auto* const pInto = reinterpret_cast<uint8_t*>(&Into);

    for (size_t Index = 0; Index < kNumbers; ++Index)
    {
        float Value;
        int32_t Whole;
        memcpy(&Value, pFrom + Index * sizeof(float), sizeof(float));
        memcpy(&Whole, &Value, sizeof(float));

        if (Value != CameraStage::kNotSet && Whole != kNotSetWhole)
        {
            memcpy(pInto + Index * sizeof(float), &Value, sizeof(float));
        }
    }
}

/** @brief Turned about the axis that points up. */
static CVector TurnAboutUp(const CVector& Point, float Yaw) noexcept
{
    const float Sine = std::sin(Yaw);
    const float Cosine = std::cos(Yaw);

    return { Point.m_X * Cosine + Point.m_Z * Sine, Point.m_Y, Point.m_Z * Cosine - Point.m_X * Sine };
}

/** @brief All layers as 0x140656210 (read) leaves them. */
CSnowCamera::CSnowCamera(void)
{
    using Kind = LayeredValue<float, kDistanceLayers>::Kind;
    using ViewKind = LayeredValue<float, kViewLayers>::Kind;
    using OffsetKind = LayeredValue<Vector, kOffsetLayers>::Kind;
    using RateKind = LayeredValue<float, kRateLayers>::Kind;
    using HeightKind = LayeredValue<float, 2>::Kind;

    static constexpr float kView = 30.0f;
    static constexpr float kRate = 0.1f;
    static constexpr float kLag = 1.0f;
    static constexpr float kEpsilonOfRate = 1e-4f;
    static constexpr size_t kReplacingDistance[] = { 6, 11 };

    m_Distance.SetUp(Distance_Scene, Kind::Replaces, 0.0f, true);

    for (size_t Index = 1; Index < kDistanceLayers; ++Index)
    {
        const bool Replaces = std::ranges::find(kReplacingDistance, Index) != std::end(kReplacingDistance);
        m_Distance.SetUp(Index, Replaces ? Kind::Replaces : Kind::Adds, 0.0f);
    }

    m_View.SetUp(View_Scene, ViewKind::Replaces, kView, true);

    for (size_t Index = 1; Index < kViewLayers; ++Index)
    {
        m_View.SetUp(Index, ViewKind::Adds, 0.0f);
    }

    m_TargetOffset.SetUp(Offset_Scene, OffsetKind::Replaces, {}, true);
    m_TargetOffset.SetUp(Offset_Stage, OffsetKind::Adds, {});
    m_TargetOffset.SetUp(Offset_Action, OffsetKind::Adds, {});

    for (size_t Index = 0; Index < kRateLayers; ++Index)
    {
        m_FollowRate.SetUp(Index, RateKind::Replaces, Index == 0 ? kRate : 0.0f, Index == 0, kEpsilonOfRate);
        m_FarthestLag.SetUp(Index, RateKind::Replaces, Index == 0 ? kLag : 0.0f, Index == 0);
    }

    m_HeightRate.SetUp(0, HeightKind::Replaces, kRate, true);
    m_HeightRate.SetUp(1, HeightKind::Replaces, kRate);
}

CSnowCamera& CSnowCamera::GetInstance(void)
{
    static CSnowCamera s_Instance;

    return s_Instance;
}

void CSnowCamera::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

void CSnowCamera::Finalize(void) noexcept
{
    m_Followed = {};
    m_pParam = nullptr;
    m_bHasStage = false;
    m_Files.Reset();
}

void CSnowCamera::ReadStages(bool IsBoy)
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kParamFile))) : nullptr;
    const auto* const pParam = pFile != nullptr ? pFile->GetPayload<GameCameraParam>() : nullptr;
    m_pParam = nullptr;
    m_Stages = {};

    if (pParam == nullptr)
    {
        return;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (!Bytes.ContainsArray(pParam->m_Records.Get(), pParam->m_RecordCount))
    {
        return;
    }

    if (std::ranges::all_of(std::span(pParam->m_Records.Get(), pParam->m_RecordCount),
                            [&](const CameraRecord& Record) { return Bytes.ContainsText(Record.m_Name.Get()); }))
    {
        TakeStages(*pParam, IsBoy);
    }
}

void CSnowCamera::TakeStages(const GameCameraParam& Param, bool IsBoy) noexcept
{
    const auto Read = [&](const char* Name)
    {
        for (const CameraRecord& Record : std::span(Param.m_Records.Get(), Param.m_RecordCount))
        {
            if (strcmp(Record.m_Name.Get(), Name) == 0)
            {
                for (size_t Index = 0; Index < m_Stages.size(); ++Index)
                {
                    TakeOver(Record.m_Base, m_Stages[Index]);
                    TakeOver(Record.m_Sets[0].m_Stages[Index], m_Stages[Index]);
                }

                return true;
            }
        }

        return false;
    };

    if (Read(kBaseRecord))
    {
        m_pParam = &Param;

        if (IsBoy)
        {
            Read(kBoyRecord);
        }
    }
}

CameraLever::Range CSnowCamera::GetLeverRange(void) const noexcept
{
    CameraLever::Range Most;

    if (m_pParam != nullptr)
    {
        Most = { m_pParam->m_LeverYaw * kRadiansPerDegree, m_pParam->m_LeverPitch * kRadiansPerDegree };
    }

    return Most;
}

void CSnowCamera::SetInput(const PlayerInput& Input) noexcept
{
    m_Input = Input;

    // As long as nobody touches the stick it is still the mouse. In retail 0x140653320 (read) asks what the player has used last.
    const bool MouseMoves = Input.m_LookMouse.m_X != 0.0f || Input.m_LookMouse.m_Y != 0.0f;
    m_bIsMouse = MouseMoves || (m_bIsMouse && Input.m_Look.m_X == 0.0f && Input.m_Look.m_Y == 0.0f);
}

void CSnowCamera::SetDistance(float Metres, float Rate) noexcept { m_Distance.Start(Distance_Scene, Metres, LerpOption::ByRate(Rate)); }

void CSnowCamera::Follow(const snow::ActorActionBody& Actor, bool IsBoy)
{
    m_Input = {};
    m_Followed = Actor.GetHandle();
    m_bHasStage = false;
    ReadStages(IsBoy);

    if (m_pParam != nullptr)
    {
        Begin(Actor);
    }
}

void CSnowCamera::ChangeTo(const snow::ActorActionBody& Actor, bool IsBoy)
{
    if (!m_bHasStage)
    {
        Follow(Actor, IsBoy);
        return;
    }

    m_Followed = Actor.GetHandle();
    ReadStages(IsBoy);
    UseStage(m_Stage, true);
}

void CSnowCamera::Begin(const snow::ActorActionBody& Actor)
{
    m_Looks.fill({});
    m_HandsRate = 1.0f;
    UseStage(0, true);
    LookFromBehind();
    SetDistance(kSceneDistance, 1.0f);

    // At once where it wants to be: 0x1406511D0 (read).
    UpdateDistance(0.0f);
    UpdateWanted(Actor, 0.0f);
    m_Target = m_Wanted;
    m_Height.Set(m_Wanted.m_Y);

    // It comes from somewhere else, and so its height begins at the greater rate.
    m_HeightRate.GetLerp(0).Set(GetStage().m_HeightRateFar * GetOption(m_pParam->m_Options.m_HeightRate, m_Settings.m_HeightRate));
}

void CSnowCamera::LookFromBehind(void) noexcept
{
    const CActor* const pActor = CActor::Find(m_Followed);

    if (pActor == nullptr || !m_bHasStage || IsHeldByLook())
    {
        return;
    }

    const CVector Forward = pActor->GetMatrix().GetColumn(kForwardColumn);
    m_Yaw = std::atan2(Forward.m_X, Forward.m_Z);
    m_Pitch = GetStage().m_Pitch * kRadiansPerDegree;
    m_YawTurning.Stop();
    m_PitchTurning.Stop();
    m_Turners.fill({});
}

void CSnowCamera::BeginAgain(void)
{
    const auto* const pActor = dynamic_cast<const snow::ActorActionBody*>(CActor::Find(m_Followed));

    if (pActor != nullptr && m_pParam != nullptr)
    {
        Begin(*pActor);
    }
}

void CSnowCamera::TurnTo(float Yaw, const LerpOption& Option) noexcept
{
    if (!ClaimTurner(Turner_Script, false, false))
    {
        return;
    }

    Rotator& Turner = m_Turners[Turner_Script].m_Yaw;

    if (Option.TakesTime())
    {
        Turner.Start(m_Yaw, m_Yaw + WrapAngle(Yaw - m_Yaw), Option, false);

        return;
    }

    m_Yaw = WrapAngle(Yaw);
    Turner = {};
}

void CSnowCamera::LookAlong(const CVector& Way) noexcept
{
    if (ClaimTurner(Turner_Script, false, true))
    {
        m_Yaw = GetYawOf(Way);
        m_Pitch = GetPitchOf(Way);
        m_Turners[Turner_Script] = {};
    }
}

void CSnowCamera::TurnFromBehind(float Yaw, float Pitch, const LerpOption& Option) noexcept
{
    const CActor* const pActor = CActor::Find(m_Followed);

    if (pActor == nullptr || !m_bHasStage || IsHeldByLook() || !ClaimTurner(Turner_FromBehind, false, true))
    {
        return;
    }

    Yaw += GetYawOf(pActor->GetMatrix().GetColumn(kForwardColumn));
    Pitch += GetStage().m_Pitch * kRadiansPerDegree;

    Turner& Both = m_Turners[Turner_FromBehind];

    if (Option.TakesTime())
    {
        Both.m_Yaw.Start(m_Yaw, m_Yaw + WrapAngle(Yaw - m_Yaw), Option, false);
        Both.m_Pitch.Start(m_Pitch, Pitch, Option, false);

        return;
    }

    m_Yaw = WrapAngle(Yaw);
    m_Pitch = Pitch;
    Both = {};
}

void CSnowCamera::GoOnFrom(const CCamera& Other) noexcept
{
    m_Yaw = Other.GetYaw();
    m_Pitch = Other.GetPitch();
    m_Turners.fill({});
    UpdateDistance(0.0f);

    const CMatrix& Matrix = Other.GetMatrix();
    m_Target = Matrix.GetColumn(kTranslationColumn) + Matrix.GetColumn(kForwardColumn) * m_Distance.Get();
    m_Height.Set(m_Target.m_Y);
}

/** @brief Whether an angle in degrees is a limit at all: half a turn is none. */
static bool IsLimit(float Degrees) noexcept
{
    static constexpr float kNoLimit = 180.0f - 0.05f; // 0x140AE4F44: 3.1405928 radians

    return std::fabs(Degrees) < kNoLimit;
}

void CSnowCamera::UseStatus(const CameraStatus& Status, const LerpOption& Option, const LerpOption& LimitOption) noexcept
{
    static constexpr float kNoLimit = 180.0f;

    if (Status.m_Distance > 0.0f)
    {
        m_Distance.Start(Distance_Scene, Status.m_Distance, Option);
    }

    if (Status.m_View > 0.0f)
    {
        m_View.Start(View_Scene, Status.m_View, Option);
    }

    m_TargetOffset.Start(Offset_Scene, { 0.0f, Status.m_TargetHeight, 0.0f }, Option);
    m_bIsYawLimited = Status.m_YawRange < kNoLimit;

    if (m_bIsYawLimited)
    {
        // What it is outside of the range already comes in with the time that the row has.
        m_YawMiddle = Status.m_Yaw * kRadiansPerDegree;
        const float Range = Status.m_YawRange * kRadiansPerDegree;
        const float Now = std::fabs(WrapAngle(m_Yaw - m_YawMiddle));
        m_YawRange.Start(std::max(Now, Range), Range, Now > Range ? LimitOption : LerpOption::InTime(0.0f, 0.0f));
    }

    const float Lowest = Status.m_Pitch - Status.m_PitchRange;
    const float Highest = Status.m_Pitch + Status.m_PitchRange;
    const LerpOption AtOnce = LerpOption::InTime(0.0f, 0.0f);
    const float LowestNow = std::max(m_LowestPitch.Get(), GetStage().m_LowestPitch);
    const float HighestNow = std::min(m_HighestPitch.Get(), GetStage().m_HighestPitch);

    m_LowestPitch.Start(LowestNow, IsLimit(Lowest) ? Lowest : -kNoLimit, IsLimit(Lowest) && Lowest > LowestNow ? LimitOption : AtOnce);
    m_HighestPitch.Start(HighestNow, IsLimit(Highest) ? Highest : kNoLimit,
                         IsLimit(Highest) && Highest < HighestNow ? LimitOption : AtOnce);
}

/** @brief The first half and the end of 0x14064BA70 (read), for one of its six ranges. */
void CSnowCamera::LimitYaw(float Before, float Seconds) noexcept
{
    static constexpr float kSlowsDownFrom = 0.4f; // of the way to the end of the range
    static constexpr float kIntoRange = 0.08f;    // it is not thrown into the range but goes there

    m_YawTurning.m_Factor = 1.0f;

    if (!m_bIsYawLimited)
    {
        return;
    }

    m_YawRange.Update(Seconds);
    const float Range = m_YawRange.Get();
    const float Off = WrapAngle(m_Yaw - m_YawMiddle);
    const float Step = m_YawTurning.m_Step.Get();
    const bool GoesOut = Off > 0.0f ? Step > 0.0f : Step < 0.0f;

    if (std::fabs(Off) > Range)
    {
        m_YawIntoRange.Start(Before, WrapAngle(m_YawMiddle + std::copysign(Range, Off)), LerpOption::ByRate(kIntoRange));
        m_YawIntoRange.Update(Seconds);
        m_Yaw = m_YawIntoRange.Get();

        if (GoesOut)
        {
            m_YawTurning.Stop();
        }
    }
    else if (std::fabs(Off) > Range * kSlowsDownFrom && GoesOut)
    {
        m_YawTurning.m_Factor = std::min((Range - std::fabs(Off)) / (Range * (1.0f - kSlowsDownFrom)), 1.0f);
    }
}

size_t CSnowCamera::ChooseStage(const snow::ActorActionBody& Actor) const noexcept
{
    static constexpr size_t kStand = 0;
    static constexpr size_t kWalk = 1;
    static constexpr size_t kRun = 2;
    static constexpr size_t kDash = 3;

    switch (const snow::ActionStateController& Controller = Actor.GetController(); Controller.m_Mode)
    {
    case snow::MoveMode::Dash:
        return kDash;

    case snow::MoveMode::Walk:
        return kWalk;

    case snow::MoveMode::Run:
        return kRun;

    case snow::MoveMode::Jump:
    case snow::MoveMode::SecondJump:
    case snow::MoveMode::Fall:
    case snow::MoveMode::Land:
        if (Controller.m_bLandsGoingOn)
        {
            const snow::MoveKind Kind = Actor.GetMoveKind(false);

            return Kind == snow::MoveKind::Walk ? kWalk : Kind == snow::MoveKind::Run ? kRun : kStand;
        }

        return kStand;

    default:
        return kStand;
    }
}

void CSnowCamera::StartDoorDistance(float Metres, float Rate) noexcept
{
    m_Distance.SetKind(Distance_Door, LayeredValue<float, kDistanceLayers>::Kind::Replaces);
    m_Distance.Start(Distance_Door, Metres, LerpOption::ByRate(Rate));
}

void CSnowCamera::EndDoorDistance(void) noexcept
{
    static constexpr float kRate = 0.04f; // 0x140AE0E4C

    m_Distance.End(Distance_Door, LerpOption::ByRate(kRate));
}

void CSnowCamera::StartWallShare(float From, float Seconds) noexcept
{
    static constexpr float kCurve = 0.2f; // 0x140ABEBE4
    static constexpr float kHandOver = 0.9f; // 0x140AC404C

    LerpOption Option = LerpOption::InTime(Seconds, kCurve);
    Option.m_HandOver = kHandOver;
    m_WallShare.Start(From, 1.0f, Option);
}

bool CSnowCamera::IsWithinLimits(void) const noexcept
{
    const CameraStage& Stage = GetStage();
    const float View = m_View.GetLayer(View_Scene);
    const float Distance = m_Distance.GetLayer(Distance_Scene);

    return View >= Stage.m_NarrowestView && View <= Stage.m_WidestView && Distance >= Stage.m_LeastDistance &&
           Distance <= Stage.m_GreatestDistance;
}

void CSnowCamera::UseStage(size_t Index, bool AtOnce)
{
    if (!AtOnce && m_bHasStage && m_Stage == Index)
    {
        return;
    }

    m_Stage = Index;
    m_bHasStage = true;

    const CameraStage& Stage = GetStage();
    const auto InTime = [&](float Seconds, float Curve) { return LerpOption::InTime(AtOnce ? 0.0f : Seconds, Curve); };

    if (IsWithinLimits())
    {
        m_Distance.Start(Distance_Stage, Stage.m_DistanceOffset, InTime(Stage.m_DistanceSeconds, Stage.m_DistanceCurve));
    }

    m_Distance.GetLerp(Distance_Scene).SetRate(Stage.m_DistanceRate);
    m_TargetOffset.Start(Offset_Stage, { Stage.m_TargetOffset[0], Stage.m_TargetOffset[1], Stage.m_TargetOffset[2] },
                         InTime(Stage.m_OffsetSeconds, Stage.m_OffsetCurve));
    m_FollowRate.Start(0, Stage.m_FollowRate, InTime(Stage.m_FollowSeconds, Stage.m_FollowCurve));
    m_FarthestLag.Start(0, Stage.m_FarthestLag, InTime(Stage.m_LagSeconds, Stage.m_LagCurve));
    m_HeightNear.Start(m_HeightNear.Get(), Stage.m_HeightNear, InTime(Stage.m_HeightSeconds, Stage.m_HeightCurve));
    m_HeightFar.Start(m_HeightFar.Get(), Stage.m_HeightFar, InTime(Stage.m_HeightSeconds, Stage.m_HeightCurve));
    m_LookedDistance.SetRate(Stage.m_LookUpRate);
    m_Shoulder.SetRate(Stage.m_ShoulderRate);
    m_YawTurning.SetParam(Stage.m_Yaw, AtOnce);
    m_PitchTurning.SetParam(Stage.m_PitchRotation, AtOnce);
}

/** @brief 0x1406560C0 (read). */
void CSnowCamera::Turning::SetParam(const CameraRotateParam& Param, bool AtOnce) noexcept
{
    const auto InTime = [&](float Seconds, float Curve) { return LerpOption::InTime(AtOnce ? 0.0f : Seconds, Curve); };

    m_pParam = &Param;
    m_Rate.Start(m_Rate.Get(), Param.m_Rate, InTime(Param.m_RateSeconds, Param.m_RateCurve));
    m_LetGoRate.Start(m_LetGoRate.Get(), Param.m_LetGoRate, InTime(Param.m_LetGoSeconds, Param.m_LetGoCurve));
}

void CSnowCamera::Turning::Prepare(float Seconds) noexcept
{
    m_Rate.Update(Seconds);
    m_LetGoRate.Update(Seconds);
}

void CSnowCamera::Turning::TurnByStick(float Stick, float Step, float Rate, float Seconds) noexcept
{
    const float Now = m_Step.Get();

    if (std::fabs(Stick) >= m_pParam->m_DeadZone)
    {
        const bool TurnsBack = (Now < 0.0f || Step <= 0.0f) && (Now > 0.0f || Step >= 0.0f);
        const float Share = std::clamp((TurnsBack ? m_pParam->m_TurnBackRate : m_Rate.Get()) * Rate, 0.0f, 1.0f);
        m_bTurns = true;
        m_LetGoFrames = 0.0f;
        m_Step.Start(Now, Step * m_Factor, LerpOption::ByRate(Share));
    }
    else if (m_bTurns && m_LetGoFrames < static_cast<float>(m_pParam->m_Unhurried))
    {
        m_LetGoFrames += Seconds * kFramesPerSecond;
    }
    else
    {
        m_Step.Start(Now, 0.0f, LerpOption::ByRate(std::clamp(m_LetGoRate.Get() * Rate, 0.0f, 1.0f)));
        m_bTurns = false;
        m_LetGoFrames = 0.0f;
    }

    m_Step.Update(Seconds);
}

void CSnowCamera::Turning::TurnByMouse(float Counts, float Speed, float Most, const MouseSmoothing& Smoothing, float Seconds) noexcept
{
    static constexpr float kNoCount = 0.001f;
    static constexpr float kLeastCount = 1.0f;

    const float Before = m_Counts.Get();

    if (std::fabs(Counts) <= kNoCount)
    {
        m_Counts.Start(Before, 0.0f, LerpOption::ByRate(Smoothing.m_CountStopRate));
    }
    else if (Before * Counts < 0.0f)
    {
        m_Counts.Set(Counts); // the other way: at once
        m_Counts.SetRate(1.0f);
    }
    else
    {
        const float Quick = GetPart(std::fabs(Counts), Smoothing.m_Counts[0], Smoothing.m_Counts[1]);
        m_Counts.SetTarget(Counts);
        m_Counts.SetRate(std::lerp(Smoothing.m_CountRate[0], Smoothing.m_CountRate[1], Quick));
    }

    m_Counts.Update(Seconds);

    const float Smooth = m_Counts.Get();
    const float Now = m_Step.Get();

    if (std::fabs(Smooth) <= kLeastCount)
    {
        m_Step.Start(Now, 0.0f, LerpOption::ByRate(Smoothing.m_TurnStopRate));
        m_bTurns = false;
    }
    else
    {
        // By the frame and not by its time: more counts come in a longer one.
        const float PerFrame = kRadiansPerDegree / kFramesPerSecond;
        const float Step = std::clamp(Smooth * Speed * PerFrame, -Most * PerFrame, Most * PerFrame);
        const float Quick = GetPart(std::fabs(Step), Smoothing.m_TurnSpeeds[0] * PerFrame, Smoothing.m_TurnSpeeds[1] * PerFrame);
        const float Rate = std::lerp(Smoothing.m_TurnRate[0], Smoothing.m_TurnRate[1], Quick);
        m_Step.Start(Now, Step, LerpOption::ByRate(Now * Step < 0.0f ? Smoothing.m_TurnStopRate : Rate));
        m_bTurns = true;
    }

    m_LetGoFrames = 0.0f;
    m_Step.Update(Seconds);
}

/** @brief 0x14034A210 (read). */
bool CSnowCamera::ClaimTurner(TurnerNumber Number, bool IfNotByHand, bool AtOnce, bool StopsHands) noexcept
{
    static constexpr float kEndRate = 0.2f;

    if (IfNotByHand && m_bIsTurnedByHand)
    {
        return false;
    }

    for (size_t Other = kTurners - 1; Other > Number; --Other)
    {
        Turner& Before = m_Turners[Other];

        if (Before.IsOn())
        {
            return false;
        }

        Before.m_Yaw.Stop();
        Before.m_Pitch.Stop();
    }

    for (size_t Other = 0; Other < Number; ++Other)
    {
        if (AtOnce)
        {
            m_Turners[Other].m_Yaw.Stop();
            m_Turners[Other].m_Pitch.Stop();
        }
        else
        {
            m_Turners[Other].m_Yaw.End(LerpOption::ByRate(kEndRate));
            m_Turners[Other].m_Pitch.End(LerpOption::ByRate(kEndRate));
        }
    }

    if (StopsHands)
    {
        m_YawTurning.Stop();
        m_PitchTurning.Stop();
    }

    return true;
}

void CSnowCamera::Rotator::Start(float From, float To, const LerpOption& Option, bool EndsByHand, bool EndsThere) noexcept
{
    m_Step.Set(0.0f);
    m_Step.SetRate(1.0f);
    m_bIsOn = true;
    m_bEnds = false;
    m_bEndsThere = EndsThere;
    m_bEndsByHand = EndsByHand;
    m_Angle.Start(From, To, Option);
    m_bIsStarting = m_Angle.IsTimed();
}

void CSnowCamera::Rotator::End(const LerpOption& Option) noexcept
{
    if (!m_bIsOn && !m_bEnds)
    {
        return;
    }

    m_bIsOn = false;
    m_bEnds = true;
    m_bIsStarting = false;
    m_Angle.Set(0.0f);
    m_Step.Start(m_Step.Get(), 0.0f, Option);
}

float CSnowCamera::Rotator::Update(float Angle, float Seconds, bool IsTurnedByHand) noexcept
{
    static constexpr float kRateByHand = 0.2f;

    if (m_bIsOn && m_bEndsByHand && IsTurnedByHand)
    {
        End(LerpOption::ByRate(kRateByHand));
    }

    if (m_bIsOn)
    {
        const bool IsTimed = m_Angle.IsTimed();

        if (!IsTimed)
        {
            m_Angle.SetValue(Angle);
        }

        m_Angle.Update(Seconds);

        // A way for which there was a time ends when that is over.
        if (m_Angle.IsGoing() && (!m_bIsStarting || m_Angle.IsTimed()))
        {
            float Step = m_Angle.GetStep();

            if (IsTimed)
            {
                m_Step.Set(Step);
            }
            else
            {
                const float Most = m_MostSpeed >= 0.0f ? m_MostSpeed * kRadiansPerDegree * Seconds : std::fabs(Step);
                Step = std::clamp(Step, -Most, Most);
                m_Step.SetTarget(Step);
            }

            m_Step.Update(Seconds);

            return m_Step.Get();
        }

        const float Goal = m_Angle.GetTarget();
        m_Angle.SetValue(Goal);
        const float Last = m_Angle.GetStep();

        if (m_bEndsThere)
        {
            Stop();
        }
        else
        {
            m_Angle.Set(Goal);
            m_Step.Set(0.0f);
            m_bIsStarting = false;
        }

        return Last;
    }

    if (!m_bEnds)
    {
        return 0.0f;
    }

    m_Step.Update(Seconds);
    m_bEnds = m_Step.IsGoing();

    return m_Step.Get();
}

void CSnowCamera::StartForAction(snow::ActionLayer Layer, const CVector& Value, bool Adds, bool EndsByHand,
                                 const LerpOption& Option) noexcept
{
    if (snow::BuddyTurn::IsOn())
    {
        return;
    }

    using snow::ActionLayer;
    using ViewKind = LayeredValue<float, kViewLayers>::Kind;
    using OffsetKind = LayeredValue<Vector, kOffsetLayers>::Kind;

    const bool NeedsRoom = Layer == snow::ActionLayer::View || Layer == snow::ActionLayer::Distance;

    if (NeedsRoom && !IsWithinLimits())
    {
        return;
    }

    m_bEndsByHand[static_cast<size_t>(Layer)] = EndsByHand;

    switch (Layer)
    {
    case snow::ActionLayer::View:
        m_View.SetKind(View_Action, Adds ? ViewKind::Adds : ViewKind::Replaces);
        m_View.Start(View_Action, Value.m_X, Option);
        break;

    case snow::ActionLayer::Distance:
        m_Distance.Start(Distance_Action, Value.m_X, Option);
        break;

    case snow::ActionLayer::FollowRate:
        m_FollowRate.Start(kRateOfAction, std::clamp(Value.m_X, 0.0f, 1.0f), Option);
        break;

    case snow::ActionLayer::HeightRate:
        m_HeightRate.Start(kRateOfAction, Value.m_X, Option);
        break;

    case snow::ActionLayer::Offset:
        m_TargetOffset.SetKind(Offset_Action, Adds ? OffsetKind::Adds : OffsetKind::Replaces);
        m_TargetOffset.Start(Offset_Action, Value, Option);
        break;

    case snow::ActionLayer::Pitch:
        m_Turners[Turner_FromBehind] = {};

        if (!ClaimTurner(Turner_Action, true, true))
        {
            break;
        }

        if (Option.TakesTime())
        {
            m_Turners[Turner_Action].m_Pitch.Start(m_Pitch, WrapAngle(Value.m_X), Option, true);
        }
        else
        {
            m_Pitch = WrapAngle(Value.m_X);
            m_Turners[Turner_Action].m_Pitch = {};
        }

        break;
    }
}

void CSnowCamera::EndForAction(snow::ActionLayer Layer, const LerpOption& Option) noexcept
{
    if (snow::BuddyTurn::IsOn())
    {
        return;
    }

    // As in retail, a layer that the player's hands have ended goes back once more, from where it was then.
    switch (Layer)
    {
    case snow::ActionLayer::View:
        m_View.End(View_Action, Option);
        break;

    case snow::ActionLayer::Distance:
        m_Distance.End(Distance_Action, Option);
        break;

    case snow::ActionLayer::FollowRate:
        m_FollowRate.End(kRateOfAction, Option);
        break;

    case snow::ActionLayer::HeightRate:
        m_HeightRate.End(kRateOfAction, Option);
        break;

    case snow::ActionLayer::Offset:
        m_TargetOffset.End(Offset_Action, Option);
        break;

    case snow::ActionLayer::Pitch:
        m_Turners[Turner_Action].m_Pitch.End(Option);
        break;
    }
}

bool CSnowCamera::IsNearEnoughToShake(float Farthest) const noexcept
{
    return IsWithinLimits() && m_Distance.GetLayer(Distance_Scene) <= Farthest;
}

void CSnowCamera::EndByHand(void) noexcept
{
    static constexpr float kRate = 0.1f;
    static constexpr float kHeightRate = 0.06f;

    if (!m_YawTurning.m_bTurns && !m_PitchTurning.m_bTurns)
    {
        return;
    }

    for (size_t Index = 0; Index < snow::kActionLayers; ++Index)
    {
        if (std::exchange(m_bEndsByHand[Index], false))
        {
            const auto Layer = static_cast<snow::ActionLayer>(Index);
            EndForAction(Layer, LerpOption::ByRate(Layer == snow::ActionLayer::HeightRate ? kHeightRate : kRate));
        }
    }
}

void CSnowCamera::PullWhileTurning(void) noexcept
{
    static constexpr float kEndRate = 0.1f;

    const CameraStage& Stage = GetStage();

    if (!m_Settings.m_bTurningPulls || m_bIsMouse || !IsWithinLimits())
    {
        const LerpOption End = LerpOption::ByRate(m_bIsMouse ? Stage.m_TurnedRate : kEndRate);

        if (m_View.IsOn(View_Turning))
        {
            m_View.End(View_Turning, End);
        }

        if (m_Distance.IsOn(Distance_Turning))
        {
            m_Distance.End(Distance_Turning, End);
        }

        return;
    }

    const float Speed = std::fabs(m_YawStep) * kFramesPerSecond;
    const float Least = Stage.m_TurningSpeedLeast * kRadiansPerDegree;
    const bool IsQuick = Stage.m_TurningSpeedLeast > 0.0f && Speed >= Least;
    const float Pull = IsQuick ? GetPart(Speed, Least, Stage.m_TurningSpeedMost * kRadiansPerDegree) * Stage.m_TurningPull : 0.0f;
    const LerpOption Option = LerpOption::ByRate(IsQuick ? Stage.m_TurningRate : Stage.m_TurnedRate);

    if (Stage.m_TurningPulls != 0)
    {
        m_Distance.Start(Distance_Turning, Pull, Option);
    }
    else
    {
        m_View.Start(View_Turning, Pull, Option);
    }
}

void CSnowCamera::LookUp(float Seconds) noexcept
{
    const CameraStage& Stage = GetStage();
    const float Lowest = Stage.m_LowestPitch * kRadiansPerDegree;
    const float Far = GetPart(m_Distance.Get(), Stage.m_LookUpNear, Stage.m_LookUpFar);
    const float Begin = std::lerp(Stage.m_LookUpPitchFar, Stage.m_LookUpPitchNear, 1.0f - Far) * kRadiansPerDegree;
    const float Shoulder = Stage.m_ShoulderPitch * kRadiansPerDegree;
    const auto GetWeight = [&](float From) { return m_Pitch < From && From != Lowest ? GetPart(-m_Pitch, -From, -Lowest) : 0.0f; };

    m_LookUpWeight = GetWeight(Begin);
    m_Shoulder.SetTarget(CVector{ Stage.m_ShoulderOffset[0], Stage.m_ShoulderOffset[1], Stage.m_ShoulderOffset[2] } * GetWeight(Shoulder));
    m_Shoulder.Update(Seconds);
}

void CSnowCamera::UpdateDistance(float Seconds) noexcept
{
    static constexpr float kNearest = 0.1f;
    static constexpr float kNear = 1.0f;

    const CameraStage& Stage = GetStage();
    m_Distance.Update(Seconds);

    float Distance =
        std::min(m_Distance.Get(), std::max(Stage.m_GreatestOfAll, m_Distance.GetLayer(Distance_Scene))) * Stage.m_DistanceScale;
    Distance = std::min(Distance, m_Farthest.value_or(Distance)); // the place of this in retail's sum is inferred

    if (m_LookUpWeight > 0.0f)
    {
        Distance -= (Distance - Stage.m_LookUpDistance) * m_LookUpWeight;
        m_LookedDistance.SetTarget(Distance);
    }
    else if (m_LookedDistance.IsGoing())
    {
        m_LookedDistance.SetTarget(Distance);
    }
    else
    {
        m_LookedDistance.Set(Distance);
    }

    m_LookedDistance.Update(Seconds);

    const float Scene = m_Distance.GetLayer(Distance_Scene);
    m_EyeDistance = std::max(Scene <= kNear ? Scene : m_LookedDistance.Get(), kNearest);
}

CVector CSnowCamera::GetPlaceOf(const snow::ActorActionBody& Actor) const noexcept
{
    static constexpr float kBehind = 0.01f;

    return Actor.GetPosition() - Actor.GetMatrix().GetColumn(kForwardColumn) * kBehind;
}

void CSnowCamera::UpdateWanted(const snow::ActorActionBody& Actor, float Seconds)
{
    static constexpr float kGap = 0.01f;

    m_TargetOffset.Update(Seconds);

    // Past the player's shoulder, as the camera stands; then the offset, as the camera has been turned.
    const CVector Place = GetPlaceOf(Actor);
    const CVector Forward = m_Matrix.GetColumn(kForwardColumn);
    const CVector Flat = { Forward.m_X, 0.0f, Forward.m_Z };
    const CVector Ahead = GetLength(Flat) > 0.0f ? GetDirection(Flat) : Actor.GetMatrix().GetColumn(kForwardColumn);
    const CVector Left = { Ahead.m_Z, 0.0f, -Ahead.m_X };
    const CVector& Shoulder = m_Shoulder.Get();
    CVector Offset = Left * Shoulder.m_X + kUp * Shoulder.m_Y + Ahead * Shoulder.m_Z + TurnAboutUp(m_TargetOffset.Get(), m_Yaw);

    // Not through a wall that the player stands at.
    const CVector From = Place + m_TargetOffset.Get(Offset_Action);

    if (const CVector Way = Place + Offset - From; DotProduct(Way, Way) > 0.0f)
    {
        const CollisionHit Between = CollisionWorld::GetInstance().CheckLine(From, Place + Offset, ToMask(CollisionGroup::Solid));

        if (Between.m_bHit)
        {
            Offset = Between.m_Point + Between.m_Normal * (m_pParam->m_Radius + kGap) - Place;
        }
    }

    m_Wanted = Place + Offset;
    m_Wanted.m_Y = std::min(m_Wanted.m_Y, m_HighestTarget.value_or(m_Wanted.m_Y));
    m_Height.SetTarget(m_Wanted.m_Y);
}

void CSnowCamera::UpdateHeightRate(float Seconds) noexcept
{
    static constexpr float kRate = 0.1f;

    const CameraStage& Stage = GetStage();
    m_HeightNear.Update(Seconds);
    m_HeightFar.Update(Seconds);

    const float Off = std::fabs(m_Wanted.m_Y - m_Target.m_Y);
    const float Near = m_HeightNear.Get();
    const float Far = m_HeightFar.Get();
    const float Rate = Near < Far ? std::lerp(Stage.m_HeightRateNear, Stage.m_HeightRateFar, GetPart(Off, Near, Far)) : 1.0f;

    m_HeightRate.Start(0, Rate * GetOption(m_pParam->m_Options.m_HeightRate, m_Settings.m_HeightRate), LerpOption::ByRate(kRate));
    m_HeightRate.Update(Seconds);
    m_Height.SetRate(m_HeightRate.Get());
}

/** @brief The part of the stick beyond its dead zone. 0x140648210 (read). */
static float CutDeadZone(float Stick, float DeadZone) noexcept
{
    return std::copysign(std::fabs(Stick) >= DeadZone ? std::min((std::fabs(Stick) - DeadZone) / (1.0f - DeadZone), 1.0f) : 0.0f, Stick);
}

void CSnowCamera::TurnByHand(float Seconds) noexcept
{
    static constexpr float kByHandSeconds = 0.1f;

    const CameraStage& Stage = GetStage();
    const CameraOptionTables& Options = m_pParam->m_Options;
    const float YawSign = m_Settings.m_bInvertsYaw ? 1.0f : -1.0f;
    const float PitchSign = m_Settings.m_bInvertsPitch ? 1.0f : -1.0f;
    const StickInput Rate = { m_HandsRate * m_ScriptHandsRates[0], m_HandsRate * m_ScriptHandsRates[1] };
    const StickInput Mouse = { m_Input.m_LookMouse.m_X * Rate.m_X, m_Input.m_LookMouse.m_Y * Rate.m_Y };
    const StickInput Stick = { CutDeadZone(m_Input.m_Look.m_X, Stage.m_Yaw.m_DeadZone) * Rate.m_X,
                               CutDeadZone(m_Input.m_Look.m_Y, Stage.m_PitchRotation.m_DeadZone) * Rate.m_Y };

    m_YawTurning.Prepare(Seconds);
    m_PitchTurning.Prepare(Seconds);

    if (m_bIsMouse)
    {
        const MouseSmoothing& Smoothing = m_pParam->m_Mouse;
        m_YawTurning.TurnByMouse(Mouse.m_X * YawSign, m_pParam->m_MouseSpeed * GetOption(Options.m_MouseSpeed, m_Settings.m_YawSpeed),
                                 m_pParam->m_MouseMost[0], Smoothing, Seconds);
        m_PitchTurning.TurnByMouse(Mouse.m_Y * -PitchSign,
                                   m_pParam->m_MouseSpeed * GetOption(Options.m_MouseSpeed, m_Settings.m_PitchSpeed),
                                   m_pParam->m_MouseMost[1], Smoothing, Seconds);
    }
    else
    {
        const float Step = m_pParam->m_StickSpeed * kRadiansPerDegree * Seconds;
        const float X = Stick.m_X * YawSign;
        const float Y = Stick.m_Y * PitchSign;
        m_YawTurning.TurnByStick(X, X * Step * GetOption(Options.m_StickSpeed, m_Settings.m_YawSpeed),
                                 GetOption(Options.m_StickRate[0], m_Settings.m_YawRate), Seconds);
        m_PitchTurning.TurnByStick(Y, Y * Step * GetOption(Options.m_StickSpeed, m_Settings.m_PitchSpeed),
                                   GetOption(Options.m_StickRate[1], m_Settings.m_PitchRate), Seconds);
    }

    const bool Turns = m_YawTurning.m_bTurns || m_PitchTurning.m_bTurns;
    m_HandSeconds = Turns ? m_HandSeconds + Seconds : 0.0f;
    m_bIsTurnedByHand = Turns && (m_bIsTurnedByHand || m_HandSeconds >= kByHandSeconds);
}

void CSnowCamera::EndSwing(Swing& Which, Rotator& Turner) noexcept
{
    Which.m_Start.Set(0.0f);
    Which.m_Speed.Set(0.0f);
    Which.m_Seconds = 0.0f;
    Which.m_bIsOn = false;
    Turner.End(LerpOption::ByRate(GetStage().m_Swing.m_StopRate));
}

void CSnowCamera::SwingAxis(Swing& Which, Rotator& Turner, const CameraSwingParam& Param, float Angle, float Target, bool IsYaw,
                            float Seconds) noexcept
{
    static constexpr float kArrived = 2.0f * kRadiansPerDegree;

    const CameraOptionTables& Options = m_pParam->m_Options;
    Which.m_Seconds += Seconds;

    if (Which.m_Seconds < Param.m_Delay * GetOption(Options.m_SwingDelay, m_Settings.m_SwingDelay))
    {
        return;
    }

    const float Rate = IsYaw ? Param.m_YawRate : Param.m_PitchRate;
    Which.m_Start.Start(Which.m_Start.Get(), 1.0f, LerpOption::ByRate(Param.m_StartRate));
    Which.m_Start.Update(Seconds);

    if (ClaimTurner(Turner_Swing, true, false))
    {
        Turner.Start(Angle, Target, LerpOption::ByRate(Rate), true);
    }

    Which.m_bIsOn = true;

    if (std::fabs(WrapAngle(Target - Angle)) < kArrived)
    {
        EndSwing(Which, Turner);

        return;
    }

    const float Speed = (IsYaw ? Param.m_YawSpeed : Param.m_PitchSpeed) * GetOption(Options.m_SwingSpeed, m_Settings.m_SwingSpeed);
    Which.m_Speed.SetTarget(Speed * Which.m_Start.Get());
    Which.m_Speed.SetRate(IsYaw ? Param.m_YawSpeedRate : Param.m_PitchSpeedRate);
    Which.m_Speed.Update(Seconds);
    Turner.m_MostSpeed = Which.m_Speed.Get();
}

void CSnowCamera::SwingAfter(const snow::ActorActionBody& Actor, float Seconds) noexcept
{
    const CameraSwingParam& Param = GetStage().m_Swing;
    const snow::MoveMode Mode = Actor.GetController().m_Mode;
    const bool Goes = Mode == snow::MoveMode::Walk || Mode == snow::MoveMode::Run || Mode == snow::MoveMode::Dash;

    const bool IsTurnedByOthers = std::any_of(m_Turners.begin() + Turner_Swing + 1, m_Turners.end(),
                                              [](const Turner& Each) { return Each.m_Yaw.m_bIsOn || Each.m_Pitch.m_bIsOn; });

    if (Param.m_Delay <= 0.0f || !Goes || m_bIsTurnedByHand || IsTurnedByOthers || !IsWithinLimits())
    {
        EndSwing(m_YawSwing, m_Turners[Turner_Swing].m_Yaw);
        EndSwing(m_PitchSwing, m_Turners[Turner_Swing].m_Pitch);

        return;
    }

    const CVector Forward = Actor.GetMatrix().GetColumn(kForwardColumn);
    const float Yaw = std::atan2(Forward.m_X, Forward.m_Z);
    const float Pitch = GetStage().m_Pitch * kRadiansPerDegree;
    const float YawLeft = WrapAngle(Yaw - m_Yaw);
    const float PitchLeft = WrapAngle(Pitch - m_Pitch);
    const float YawInside = Param.m_YawInside * kRadiansPerDegree;

    if (std::fabs(YawLeft) > (m_YawSwing.m_bIsOn ? Param.m_YawInside : Param.m_YawOutside) * kRadiansPerDegree)
    {
        SwingAxis(m_YawSwing, m_Turners[Turner_Swing].m_Yaw, Param, m_Yaw, YawLeft <= 0.0f ? Yaw + YawInside : WrapAngle(Yaw - YawInside),
                  true, Seconds);
    }
    else
    {
        EndSwing(m_YawSwing, m_Turners[Turner_Swing].m_Yaw);
    }

    if (std::fabs(PitchLeft) > (m_PitchSwing.m_bIsOn ? Param.m_PitchInside : Param.m_PitchOutside) * kRadiansPerDegree)
    {
        SwingAxis(m_PitchSwing, m_Turners[Turner_Swing].m_Pitch, Param, m_Pitch, Pitch + Param.m_PitchInside * kRadiansPerDegree, false,
                  Seconds);
    }
    else
    {
        EndSwing(m_PitchSwing, m_Turners[Turner_Swing].m_Pitch);
    }
}

void CSnowCamera::UpdateAngles(snow::ActorActionBody& Actor, float Seconds) noexcept
{
    static constexpr float kSlowsDown = 30.0f * kRadiansPerDegree; // so near to the last angle it turns more slowly

    const CameraStage& Stage = GetStage();
    TurnByHand(Seconds);
    UpdateLooks(Actor, Seconds);
    SwingAfter(Actor, Seconds);

    m_YawStep = m_YawTurning.m_Step.Get();
    float PitchStep = m_PitchTurning.m_Step.Get();

    for (Turner& Each : m_Turners)
    {
        m_YawStep += Each.m_Yaw.Update(m_Yaw, Seconds, m_bIsTurnedByHand);
        PitchStep += Each.m_Pitch.Update(m_Pitch, Seconds, m_bIsTurnedByHand);
    }

    const float Before = m_Yaw;
    m_Yaw = WrapAngle(m_Yaw + m_YawStep);
    LimitYaw(Before, Seconds);

    m_LowestPitch.Update(Seconds);
    m_HighestPitch.Update(Seconds);
    const float Lowest = std::max(Stage.m_LowestPitch, m_LowestPitch.Get()) * kRadiansPerDegree;
    const float Highest = std::max(std::min(Stage.m_HighestPitch, m_HighestPitch.Get()) * kRadiansPerDegree, Lowest);
    const float Pitch = m_Pitch + PitchStep;
    m_Pitch = std::clamp(Pitch, Lowest, Highest);
    m_PitchTurning.m_Factor = 1.0f;

    if (m_Pitch != Pitch || (PitchStep != 0.0f && m_Pitch == (PitchStep < 0.0f ? Lowest : Highest)))
    {
        m_PitchTurning.Stop();
    }
    else if (PitchStep != 0.0f)
    {
        m_PitchTurning.m_Factor = std::min((PitchStep < 0.0f ? m_Pitch - Lowest : Highest - m_Pitch) / kSlowsDown, 1.0f);
    }
}

void CSnowCamera::FollowTarget(float Seconds) noexcept
{
    tp::mot::CDampNo<CVector, true> Damp;
    Damp.m_Value = m_Target;
    Damp.m_Goal = m_Wanted;
    Damp.m_Rate = m_FollowRate.Get() * GetOption(m_pParam->m_Options.m_FollowRate, m_Settings.m_FollowRate);
    Damp.Step(Seconds * kFramesPerSecond);
    m_Target = Damp.m_Value;
    m_Height.Update(Seconds);
}

void CSnowCamera::LimitLag(void) noexcept
{
    const float Farthest = m_FarthestLag.Get();
    const CVector Way = m_Wanted - m_Target;

    if (GetLength(Way) >= Farthest)
    {
        m_Target = m_Wanted - GetDirection(Way) * Farthest;
    }

    m_Target.m_Y = m_Height.Get();
    m_Height.SetValue(std::clamp(m_Height.Get(), m_Height.GetTarget() - Farthest, m_Height.GetTarget() + Farthest));
}

void CSnowCamera::StayInFrontOfWalls(const snow::ActorActionBody& Actor, float Seconds)
{
    static constexpr float kTargetGap = 0.01f; // 0x140D4F030
    static constexpr float kEyeGap = 0.02f;    // 0x140AC24C8
    static constexpr float kOverGround = 0.1f;
    static constexpr int32_t kPushes = 3;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t Solid = ToMask(CollisionGroup::Solid);
    const float Radius = m_pParam->m_Radius;
    CVector Target = m_Target;
    CVector Eye = m_Matrix.GetColumn(kTranslationColumn);
    const CVector Free = Eye;

    if (const CollisionHit Near = World.CheckSphere(Target, Radius, Solid); Near.m_bHit)
    {
        Target = Near.m_Point + Near.m_Normal * (Radius + kTargetGap);
    }

    // The target lags, and so there may be a wall between it and the player.
    const CVector Player = Actor.GetPosition() + m_TargetOffset.Get(Offset_Action);

    if (const CollisionHit Behind = World.CheckLine(Player, Target, Solid); Behind.m_bHit)
    {
        Target = Behind.m_Point + Behind.m_Normal * (Radius + kTargetGap);
    }

    // Looking up it does not go into the ground.
    if (m_LookUpWeight > 0.0f)
    {
        Eye.m_Y = std::max(Eye.m_Y, Actor.GetPosition().m_Y + Radius + kOverGround);
    }

    if (const CollisionHit Between = World.CheckLine(Target, Eye, Solid); Between.m_bHit)
    {
        Eye = Between.m_Point + Between.m_Normal * (Radius + kEyeGap);
        m_PulledIn.Set(m_EyeDistance - GetLength(Eye - Target));
    }
    else
    {
        m_PulledIn.SetTarget(0.0f);

        if (m_PulledIn.IsGoing())
        {
            m_PulledIn.SetRate(m_pParam->m_FromWallRate);
            m_PulledIn.Update(Seconds);

            const CVector Nearer = Target + GetDirection(Eye - Target) * (m_EyeDistance - m_PulledIn.Get());

            if (World.CheckLine(Target, Nearer, Solid).m_bHit)
            {
                m_PulledIn.Set(0.0f);
            }
            else
            {
                Eye = Nearer;
            }
        }
    }

    for (int32_t Push = 0; Push < kPushes; ++Push)
    {
        const CollisionHit Near = World.CheckSphere(Eye, Radius, Solid);

        if (!Near.m_bHit)
        {
            break;
        }

        Eye = Near.m_Point + Near.m_Normal * (Radius + kEyeGap);
    }

    m_WallShare.Update(Seconds);
    m_Matrix.SetColumn(kTranslationColumn, Free + (Eye - Free) * m_WallShare.Get());
}

void CSnowCamera::Calculate(bool IsActive, float Seconds)
{
    auto* const pActor = dynamic_cast<snow::ActorActionBody*>(CActor::Find(m_Followed));

    if (!IsActive || pActor == nullptr || !m_bHasStage)
    {
        return;
    }

    UseStage(ChooseStage(*pActor), false);
    EndByHand();
    PullWhileTurning();
    LookUp(Seconds);
    UpdateDistance(Seconds);
    m_View.Update(Seconds);
    m_FieldOfView = m_View.Get() * kRadiansPerDegree;
    UpdateWanted(*pActor, Seconds);
    UpdateHeightRate(Seconds);
    m_FollowRate.Update(Seconds);
    m_FarthestLag.Update(Seconds);
    UpdateAngles(*pActor, Seconds);

    FollowTarget(Seconds);
    m_Matrix = MakeOrbit(m_Target, m_Yaw, m_Pitch, 0.0f, m_EyeDistance);
    LimitLag();
    if (CameraManager::GetInstance().Collides())
    {
        StayInFrontOfWalls(*pActor, Seconds);
    }
}
