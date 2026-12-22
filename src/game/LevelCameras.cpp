#include "game/LevelCameras.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <string>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CFixPositionCamera.h"
#include "game/CSnowCamera.h"
#include "game/PlayableManager.h"
#include "game/ResCTFL.h"

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

LevelCameras& LevelCameras::GetInstance(void)
{
    static LevelCameras s_Instance;

    return s_Instance;
}

void LevelCameras::Load(const char* pMapName)
{
    m_Files =
        AssetManager::GetInstance().Load(AssetManager::Owner::Level, ("snow/struct2bin/" + std::string(pMapName) + "_camera").c_str());
    m_Number = kNone;
    capgras::NotBuilt(0x140340C20, "the rails on which a camera goes through a map");
}

void LevelCameras::Unload(void) noexcept
{
    CameraManager::GetInstance().Remove(CFixPositionCamera::GetInstance());
    m_Files.Reset();
    m_Number = kNone;
}

const CameraStatus& LevelCameras::GetStatus(int32_t Number) const noexcept
{
    // 0x14116DD38
    static constexpr CameraStatus kUsual = {
        CameraStatus::Kind::Free, 0, 180.0f, 0.0f, 20.0f, 180.0f, 0.0f, 20.0f, 6.5f, 0.0f, 50.0f, 1, {}
    };

    if (m_Files && m_Files->IsReady() && Number >= 0)
    {
        for (const std::unique_ptr<tp::res::Resource>& Resource : m_Files->GetResources())
        {
            if (const auto* const pTable = dynamic_cast<const ResCTFL*>(Resource.get()))
            {
                const std::span<const CameraStatus> Rows = pTable->GetRecords<CameraStatus>(CameraStatus::kVersion);

                return static_cast<size_t>(Number) < Rows.size() ? Rows[static_cast<size_t>(Number)] : kUsual;
            }
        }
    }

    return kUsual;
}

CCamera* LevelCameras::Prepare(Which Camera) const
{
    static constexpr float kUsualView = 0.8f; // radians

    CFixPositionCamera& Fixed = CFixPositionCamera::GetInstance();

    switch (Camera)
    {
    case Which::Free:
        return &CSnowCamera::GetInstance();

    case Which::Fixed:
        // Where the last row or command has put it.
        Fixed.SetFieldOfView(m_Number != kNone ? GetStatus(m_Number).m_View * kRadiansPerDegree : kUsualView, 0.0f);
        Fixed.Calculate(true, 0.0f);
        CameraManager::GetInstance().Add(Fixed);

        return &Fixed;

    default:
        capgras::NotBuilt(0x1406E4B50, "the cameras that look at an enemy or belong to a scene");

        return nullptr;
    }
}

void LevelCameras::Change(Which Camera, float Seconds, CameraBlend Blend)
{
    if (CCamera* const pCamera = Prepare(Camera))
    {
        CameraManager::GetInstance().SetActive(*pCamera, Seconds, Blend);
    }
}

void LevelCameras::Change(Which Camera, const LerpOption& Option, CameraBlend Blend)
{
    if (CCamera* const pCamera = Prepare(Camera))
    {
        CameraManager::GetInstance().SetActive(*pCamera, Option, Blend);
    }
}

/** @brief The last part of 0x140346B30. */
void LevelCameras::UseFixed(const CameraStatus& Status, const LerpOption& Option, CameraBlend Blend)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool IsShown = Cameras.IsActive(Camera);

    Camera.SetPlace({ Status.m_Place[0], Status.m_Place[1], Status.m_Place[2] });
    Camera.SetFieldOfView(Status.m_View * kRadiansPerDegree, IsShown ? Option.m_Seconds : 0.0f);

    if (Status.m_Kind != CameraStatus::Kind::LooksAtHim)
    {
        using namespace tp::K_MATH;
        const CMatrix Turned = MakeRotationY(Status.m_Yaw * kRadiansPerDegree) * MakeRotationX(Status.m_Pitch * kRadiansPerDegree);
        Camera.LookAlong(Turned.GetColumn(kForwardColumn));
    }
    else if (pPlayer != nullptr)
    {
        Camera.LookAt(*pPlayer, Status.m_TargetHeight);
    }

    if (!IsShown)
    {
        Camera.Calculate(true, 0.0f);
        Cameras.Add(Camera);
        Cameras.SetActive(Camera, Option, Blend);
    }
}

void LevelCameras::ChangeStatus(int32_t Number, float Seconds, CameraBlend Blend)
{
    ChangeStatus(Number, CameraManager::MakeOption(Seconds), Blend);
}

void LevelCameras::ChangeStatus(int32_t Number, const LerpOption& Option, CameraBlend Blend)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CSnowCamera& Free = CSnowCamera::GetInstance();
    const CameraStatus& Status = GetStatus(Number);
    m_Number = Number;

    if (Status.m_Kind != CameraStatus::Kind::Free)
    {
        UseFixed(Status, Option, Blend);
    }
    else if (Cameras.IsActive(Free))
    {
        Free.UseStatus(Status, Option);
    }
    else
    {
        // The way there is the blend's; the camera itself is there at once.
        Free.UseStatus(Status, CameraManager::MakeOption(0.0f));
        Cameras.SetActive(Free, Option, Blend);
    }

    if (Option.m_Seconds < 0.0f)
    {
        Free.BeginAgain();
    }
}

void LevelCameras::SetFreeDirection(int32_t Number, float Seconds, bool Turns, bool ToNearerSide)
{
    static constexpr float kLastRate = 0.04f;
    static constexpr float kQuarterTurn = 90.0f * kRadiansPerDegree;
    static constexpr float kHalfTurn = 180.0f * kRadiansPerDegree;

    CSnowCamera& Free = CSnowCamera::GetInstance();
    const CameraStatus& Status = GetStatus(Number);
    LerpOption Option = CameraManager::MakeOption(Seconds);
    Option.m_Rate = kLastRate;
    ChangeStatus(Number, Option, CameraBlend::ByTarget);

    if (Status.m_Kind == CameraStatus::Kind::Free && Turns)
    {
        const float Yaw = Status.m_Yaw * kRadiansPerDegree;
        const bool IsFar = std::fabs(std::remainder(Yaw - Free.GetYaw(), 2.0f * kHalfTurn)) > kQuarterTurn;
        Free.TurnTo(IsFar && ToNearerSide ? Yaw + kHalfTurn : Yaw, Option);
    }
}
