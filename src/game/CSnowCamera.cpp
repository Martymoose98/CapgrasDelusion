#include "game/CSnowCamera.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CollisionWorld.h"
#include "libtp/xon/ResXon.h"

using namespace tp::K_MATH;

static constexpr const char* kParamPack = "param/camera/game_camera_param";
static constexpr const char* kParamFile = "game_camera_param.bxon";
static constexpr const char* kBaseRecord = "snow_camera_base";
static constexpr const char* kBoyRecord = "boy_camera_base";
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr float kFieldOfView = 30.0f * kRadiansPerDegree; // the channel at +0x7640: 0x140656210 and 0x1406534F0 (read)
static constexpr float kSceneDistance = 6.0f;                    // what every scene begins with: 0x14070E8E0 and 0x14070ECE0 (read)

/** @brief The numbers that a record sets, over those that are there. The first bytes of a stage are not all numbers, so only these. */
static void TakeOver(const CameraStage& From, CameraStage& Into) noexcept
{
    const auto Take = [](const float& Value, float& Kept)
    {
        if (Value != CameraStage::kNotSet)
        {
            Kept = Value;
        }
    };

    for (size_t Axis = 0; Axis < std::size(From.m_TargetOffset); ++Axis)
    {
        Take(From.m_TargetOffset[Axis], Into.m_TargetOffset[Axis]);
    }

    Take(From.m_DistanceOffset, Into.m_DistanceOffset);
    Take(From.m_Pitch, Into.m_Pitch);
    Take(From.m_LowestPitch, Into.m_LowestPitch);
    Take(From.m_HighestPitch, Into.m_HighestPitch);
    Take(From.m_Yaw.m_DeadZone, Into.m_Yaw.m_DeadZone);
    Take(From.m_Yaw.m_TopSpeed, Into.m_Yaw.m_TopSpeed);
    Take(From.m_Yaw.m_SpeedUp, Into.m_Yaw.m_SpeedUp);
    Take(From.m_Yaw.m_SlowDown, Into.m_Yaw.m_SlowDown);
    Take(From.m_PitchRotation.m_DeadZone, Into.m_PitchRotation.m_DeadZone);
    Take(From.m_PitchRotation.m_TopSpeed, Into.m_PitchRotation.m_TopSpeed);
    Take(From.m_PitchRotation.m_SpeedUp, Into.m_PitchRotation.m_SpeedUp);
    Take(From.m_PitchRotation.m_SlowDown, Into.m_PitchRotation.m_SlowDown);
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
    m_Files.Reset();
}

void CSnowCamera::ReadStage(bool IsBoy)
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kParamFile))) : nullptr;
    const auto* const pParam = pFile != nullptr ? pFile->GetPayload<GameCameraParam>() : nullptr;

    m_Stage = {};
    m_bHasStage = false;

    if (pParam == nullptr)
    {
        return;
    }

    const capgras::ByteRange Bytes(pFile->GetHeader().data(), pFile->GetHeader().size());

    if (!Bytes.ContainsArray(pParam->m_Records.Get(), pParam->m_RecordCount))
    {
        return;
    }

    m_Radius = pParam->m_Radius;

    const auto Read = [&](const char* Name)
    {
        for (const CameraRecord& Record : std::span(pParam->m_Records.Get(), pParam->m_RecordCount))
        {
            if (Bytes.ContainsText(Record.m_Name.Get()) && strcmp(Record.m_Name.Get(), Name) == 0)
            {
                TakeOver(Record.m_Base, m_Stage);
                TakeOver(Record.m_Sets[0].m_Stages[0], m_Stage);

                return true;
            }
        }

        return false;
    };

    m_bHasStage = Read(kBaseRecord);

    if (m_bHasStage && IsBoy)
    {
        Read(kBoyRecord);
    }
}

void CSnowCamera::Follow(const CActor& Actor, bool IsBoy)
{
    const CVector Forward = Actor.GetMatrix().GetColumn(kForwardColumn);
    m_Followed = Actor.GetHandle();
    ReadStage(IsBoy);
    m_Yaw = std::atan2(Forward.m_X, Forward.m_Z);
    m_Pitch = m_Stage.m_Pitch * kRadiansPerDegree;
    m_YawTurning = {};
    m_PitchTurning = {};
}

float CSnowCamera::Turning::Update(float Stick, const CameraRotateParam& Param, float Seconds) noexcept
{
    const float Out = std::clamp((std::fabs(Stick) - Param.m_DeadZone) / (1.0f - Param.m_DeadZone), 0.0f, 1.0f); // 0x140648210 (read)
    const float TopSpeed = Param.m_TopSpeed * kRadiansPerDegree;
    const float Wanted = std::copysign(Out * TopSpeed, Stick);

    // Inferred: retail interpolates with two more numbers for the bend of the curve.
    const float Duration = std::fabs(Wanted) > std::fabs(m_Speed) ? Param.m_SpeedUp : Param.m_SlowDown;
    const float Most = Duration > 0.0f ? TopSpeed * Seconds / Duration : TopSpeed;
    m_Speed += std::clamp(Wanted - m_Speed, -Most, Most);

    return m_Speed * Seconds;
}

void CSnowCamera::Turn(const PlayerInput& Input, float Seconds) noexcept
{
    static constexpr float kRadiansPerPixel = 0.15f * kRadiansPerDegree; // ours: retail's setting for the mouse is not read

    if (!m_bHasStage)
    {
        return;
    }

    // To the right and down are positive for the camera, whose first column is its left.
    m_Yaw -= m_YawTurning.Update(Input.m_Look.m_X, m_Stage.m_Yaw, Seconds) + Input.m_LookMouse.m_X * kRadiansPerPixel;
    m_Pitch -= m_PitchTurning.Update(Input.m_Look.m_Y, m_Stage.m_PitchRotation, Seconds) - Input.m_LookMouse.m_Y * kRadiansPerPixel;
    m_Yaw = std::remainder(m_Yaw, 2.0f * std::numbers::pi_v<float>);
    m_Pitch = std::clamp(m_Pitch, m_Stage.m_LowestPitch * kRadiansPerDegree, m_Stage.m_HighestPitch * kRadiansPerDegree);
}

CVector CSnowCamera::StayInFrontOfWalls(CVector Target, CVector Eye) const noexcept
{
    static constexpr float kTargetGap = 0.01f; // 0x140D4F030
    static constexpr float kEyeGap = 0.02f;    // 0x140AC24C8
    static constexpr int32_t kPushes = 3;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t Solid = ToMask(CollisionGroup::Solid);

    if (const CollisionHit Near = World.CheckSphere(Target, m_Radius, Solid); Near.m_bHit)
    {
        Target = Near.m_Point + Near.m_Normal * (m_Radius + kTargetGap);
    }

    if (const CollisionHit Between = World.CheckLine(Target, Eye, Solid); Between.m_bHit)
    {
        Eye = Between.m_Point + Between.m_Normal * (m_Radius + kEyeGap);
    }

    for (int32_t Push = 0; Push < kPushes; ++Push)
    {
        const CollisionHit Near = World.CheckSphere(Eye, m_Radius, Solid);

        if (!Near.m_bHit)
        {
            break;
        }

        Eye = Near.m_Point + Near.m_Normal * (m_Radius + kEyeGap);
    }

    return Eye;
}

void CSnowCamera::Calculate(bool IsActive)
{
    const CActor* const pActor = CActor::Find(m_Followed);

    if (!IsActive || pActor == nullptr || !m_bHasStage)
    {
        return;
    }

    capgras::NotBuilt(0x14064B110, "most of what moves the camera: it follows at a fixed distance");

    const CVector Offset = { m_Stage.m_TargetOffset[0], m_Stage.m_TargetOffset[1], m_Stage.m_TargetOffset[2] };
    const CVector Target = pActor->GetPosition() + Offset;
    m_Matrix = MakeOrbit(Target, m_Yaw, m_Pitch, 0.0f, kSceneDistance + m_Stage.m_DistanceOffset);
    m_Matrix.SetColumn(kTranslationColumn, StayInFrontOfWalls(Target, m_Matrix.GetColumn(kTranslationColumn)));
    m_FieldOfView = kFieldOfView;
}
