#include "game/LevelCameras.h"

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
    m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Level, ("snow/struct2bin/" + std::string(pMapName) + "_camera").c_str());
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

void LevelCameras::Change(Which Camera, float Seconds, CameraBlend Blend)
{
    static constexpr float kUsualView = 0.8f; // radians

    CameraManager& Cameras = CameraManager::GetInstance();
    CFixPositionCamera& Fixed = CFixPositionCamera::GetInstance();

    switch (Camera)
    {
    case Which::Free:
        Cameras.SetActive(CSnowCamera::GetInstance(), Seconds, Blend);
        break;

    case Which::Fixed:
        // Where the last row or command has put it.
        Fixed.SetFieldOfView(m_Number != kNone ? GetStatus(m_Number).m_View * kRadiansPerDegree : kUsualView, 0.0f);
        Fixed.Calculate(true, 0.0f);
        Cameras.Add(Fixed);
        Cameras.SetActive(Fixed, Seconds, Blend);
        break;

    default:
        capgras::NotBuilt(0x1406E4B50, "the cameras that look at an enemy or belong to a scene");
        break;
    }
}

/** @brief The last part of 0x140346B30. */
void LevelCameras::UseFixed(const CameraStatus& Status, float Seconds, CameraBlend Blend)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool IsShown = Cameras.IsActive(Camera);

    Camera.SetPlace({ Status.m_Place[0], Status.m_Place[1], Status.m_Place[2] });
    Camera.SetFieldOfView(Status.m_View * kRadiansPerDegree, IsShown ? Seconds : 0.0f);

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
        Cameras.SetActive(Camera, Seconds, Blend);
    }
}

void LevelCameras::ChangeStatus(int32_t Number, float Seconds, CameraBlend Blend)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CSnowCamera& Free = CSnowCamera::GetInstance();
    const CameraStatus& Status = GetStatus(Number);
    m_Number = Number;

    if (Status.m_Kind != CameraStatus::Kind::Free)
    {
        UseFixed(Status, Seconds, Blend);
    }
    else if (Cameras.IsActive(Free))
    {
        Free.UseStatus(Status, CameraManager::MakeOption(Seconds));
    }
    else
    {
        // The way there is the blend's; the camera itself is there at once.
        Free.UseStatus(Status, CameraManager::MakeOption(0.0f));
        Cameras.SetActive(Free, Seconds, Blend);
    }

    if (Seconds < 0.0f)
    {
        Free.BeginAgain();
    }
}
