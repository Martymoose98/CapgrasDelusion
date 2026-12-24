#include "game/LevelCameras.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <string>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CFixPositionCamera.h"
#include "game/CPathCamera.h"
#include "game/CRailCamera.h"
#include "game/CScriptCamera.h"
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
    // The scripts write a map's name in capitals, its files have small letters: 0x1402AE050.
    std::string Name = "snow/struct2bin/" + std::string(pMapName);
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Level, (Name + "_camera").c_str());
    m_Rails = AssetManager::GetInstance().Load(AssetManager::Owner::Level, (Name + "_rail").c_str());
    m_Number = kNone;
}

void LevelCameras::Unload(void) noexcept
{
    CameraManager::GetInstance().Remove(CFixPositionCamera::GetInstance());
    CameraManager::GetInstance().Remove(CScriptCamera::GetInstance());
    CSnowCamera::GetInstance().ForgetScripts();

    for (size_t Index = 0; Index < CRailCamera::kCount; ++Index)
    {
        CameraManager::GetInstance().Remove(CRailCamera::Get(Index));
        CRailCamera::Get(Index).Clear();
        CRailCamera::Get(Index).GetLever().Clear(); // that of the fixed camera stays as the map has left it: 0x14033FFB0 (read)
    }

    m_Files.Reset();
    m_Rails.Reset();
    m_Number = kNone;
    m_Path.reset();
}

/** @brief A row of the table in a PACK, or null. */
template <typename Row>
static const Row* FindRow(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Files, int32_t Number) noexcept
{
    if (Files && Files->IsReady() && Number >= 0)
    {
        for (const std::unique_ptr<tp::res::Resource>& Resource : Files->GetResources())
        {
            if (const auto* const pTable = dynamic_cast<const ResCTFL*>(Resource.get()))
            {
                const std::span<const Row> Rows = pTable->GetRecords<Row>(Row::kVersion);

                return static_cast<size_t>(Number) < Rows.size() ? &Rows[static_cast<size_t>(Number)] : nullptr;
            }
        }
    }

    return nullptr;
}

const CameraStatus* LevelCameras::FindStatus(int32_t Number) const noexcept { return FindRow<CameraStatus>(m_Files, Number); }

void LevelCameras::ChangeRail(int32_t Number, const LerpOption& Option, CameraBlend Blend, std::optional<uint32_t> CameraWay)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CRailCamera& First = CRailCamera::Get(0);
    CRailCamera& Second = CRailCamera::Get(1);
    const bool TakesSecond = Cameras.IsActive(First) ? First.GetRail() != Number : Cameras.IsActive(Second) && Second.GetRail() == Number;
    CRailCamera& Camera = TakesSecond ? Second : First;
    const RailParam* const pRow = FindRow<RailParam>(m_Rails, Number);
    const bool IsThere = Cameras.IsActive(Camera) && Camera.GetRail() == Number;

    if (!IsThere && pRow != nullptr && Camera.SetRail(Number, *pRow))
    {
        Cameras.Add(Camera);
        Cameras.SetActive(Camera, Option, Blend);
    }
    else if (!IsThere)
    {
        capgras::Log("the map has no rail %d for its camera", Number);
    }

    if (CameraWay)
    {
        Camera.SetCameraWay(CameraWay);
    }
}

const CameraStatus& LevelCameras::GetStatus(int32_t Number) const noexcept
{
    // 0x14116DD38
    static constexpr CameraStatus kUsual = {
        CameraStatus::Kind::Free, 0, 180.0f, 0.0f, 20.0f, 180.0f, 0.0f, 20.0f, 6.5f, 0.0f, 50.0f, 1, {}
    };

    const CameraStatus* const pFound = FindStatus(Number);

    return pFound != nullptr ? *pFound : kUsual;
}

CCamera* LevelCameras::Prepare(Which Camera) const
{
    static constexpr float kUsualView = 0.8f; // radians

    CFixPositionCamera& Fixed = CFixPositionCamera::GetInstance();

    switch (Camera)
    {
    case Which::Free:
    case Which::LookAt:
    case Which::Grapple:
        return &CSnowCamera::GetInstance();

    case Which::Script:
        CameraManager::GetInstance().Add(CScriptCamera::GetInstance());

        return &CScriptCamera::GetInstance();

    case Which::Path:
        CameraManager::GetInstance().Add(CPathCamera::GetInstance());

        return &CPathCamera::GetInstance();

    case Which::Fixed:
        // Where the last row or command has put it.
        Fixed.SetFieldOfView(m_Number != kNone ? GetStatus(m_Number).m_View * kRadiansPerDegree : kUsualView, 0.0f);
        Fixed.Calculate(true, 0.0f);
        CameraManager::GetInstance().Add(Fixed);

        return &Fixed;

    default:
        return nullptr;
    }
}

bool LevelCameras::ChangeLook(Which Camera)
{
    CSnowCamera& Free = CSnowCamera::GetInstance();
    const bool IsShown = CameraManager::GetInstance().IsActive(Free);

    if (Camera == Which::Free && IsShown)
    {
        Free.EndScriptLook();
    }

    return IsShown && (Camera == Which::Free || Camera == Which::LookAt || Camera == Which::Grapple);
}

void LevelCameras::Change(Which Camera, float Seconds, CameraBlend Blend)
{
    CSnowCamera& Free = CSnowCamera::GetInstance();
    const bool Looks = Camera == Which::LookAt || Camera == Which::Grapple;

    if (CCamera* const pCamera = ChangeLook(Camera) ? nullptr : Prepare(Camera))
    {
        Free.SetKeepsScriptLook(Looks);
        CameraManager::GetInstance().SetActive(*pCamera, Seconds, Blend);
        Free.SetKeepsScriptLook(false);
    }

    if (Looks)
    {
        Free.StartScriptLook();
    }
}

void LevelCameras::Change(Which Camera, const LerpOption& Option, CameraBlend Blend)
{
    if (Camera == Which::LookAt || Camera == Which::Grapple)
    {
        CSnowCamera::GetInstance().StartScriptLook(); // here retail does not change to that camera

        return;
    }

    if (CCamera* const pCamera = ChangeLook(Camera) ? nullptr : Prepare(Camera))
    {
        CameraManager::GetInstance().SetActive(*pCamera, Option, Blend);
    }
}

void LevelCameras::ChangeOnly(Which Camera, float Seconds, CameraBlend Blend)
{
    if (CCamera* const pCamera = Prepare(Camera))
    {
        CameraManager::GetInstance().SetActive(*pCamera, Seconds, Blend);
    }
}

/** @brief The last part of 0x140346B30. */
void LevelCameras::UseFixed(const CameraStatus& Status, const LerpOption& Option, CameraBlend Blend)
{
    CameraManager& Cameras = CameraManager::GetInstance();
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool IsShown = Cameras.IsActive(Camera);
    const float Seconds = IsShown ? Option.m_Seconds : 0.0f; // else the blend goes the way

    Camera.SetPlace({ Status.m_Place[0], Status.m_Place[1], Status.m_Place[2] }, Seconds);
    Camera.SetFieldOfView(Status.m_View * kRadiansPerDegree, Seconds);

    if (Status.m_Kind != CameraStatus::Kind::LooksAtHim)
    {
        using namespace tp::K_MATH;
        const CMatrix Turned = MakeRotationY(Status.m_Yaw * kRadiansPerDegree) * MakeRotationX(Status.m_Pitch * kRadiansPerDegree);
        Camera.LookAlong(Turned.GetColumn(kForwardColumn), Seconds);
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
    m_Path.reset();

    if (FindStatus(Number) == nullptr)
    {
        capgras::Log("the map has no row %d for its camera: the usual one counts", Number);
    }

    if (Status.m_Kind != CameraStatus::Kind::Free)
    {
        UseFixed(Status, Option, Blend);
    }
    else if (Cameras.IsActive(Free))
    {
        Free.UseStatus(Status, Option, Option);
    }
    else
    {
        // The way there is the blend's; the camera itself is there at once.
        Free.UseStatus(Status, CameraManager::MakeOption(0.0f), CameraManager::MakeOption(0.0f));
        Cameras.SetActive(Free, Option, Blend);
    }

    if (Option.m_Seconds < 0.0f)
    {
        Free.BeginAgain();
    }
}

void LevelCameras::SetPath(int32_t From, int32_t To, const tp::K_MATH::CVector& Begin, const tp::K_MATH::CVector& End) noexcept
{
    m_Path = { From, To, Begin, End };
}

void LevelCameras::Update(void)
{
    static constexpr float kRate = 0.1f;
    static constexpr float kLimitRate = 0.06f;
    static constexpr float kNoLimit = 180.0f;
    static constexpr float kMiddle = 0.5f;

    CSnowCamera& Free = CSnowCamera::GetInstance();
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (!m_Path.has_value() || pPlayer == nullptr || !CameraManager::GetInstance().IsActive(Free))
    {
        return;
    }

    const tp::K_MATH::CVector Way = m_Path->m_End - m_Path->m_Begin;
    const float Squared = tp::K_MATH::DotProduct(Way, Way);
    const float Part =
        Squared > 0.0f ? std::clamp(tp::K_MATH::DotProduct(Way, pPlayer->GetPosition() - m_Path->m_Begin) / Squared, 0.0f, 1.0f) : 0.0f;

    const CameraStatus& From = GetStatus(m_Path->m_From);
    const CameraStatus& To = GetStatus(m_Path->m_To);

    // An angle without a limit does not count: then the other row's is the middle.
    const auto Turn = [Part](float RangeFrom, float AngleFrom, float RangeTo, float AngleTo)
    {
        const float Between = AngleFrom + std::remainder(AngleTo - AngleFrom, 2.0f * kNoLimit) * Part;

        return RangeFrom >= kNoLimit ? AngleTo : RangeTo >= kNoLimit ? AngleFrom : Between;
    };

    CameraStatus Between = Part > kMiddle ? To : From;
    Between.m_PitchRange = std::lerp(From.m_PitchRange, To.m_PitchRange, Part);
    Between.m_YawRange = std::lerp(From.m_YawRange, To.m_YawRange, Part);
    Between.m_Pitch = Turn(From.m_PitchRange, From.m_Pitch, To.m_PitchRange, To.m_Pitch);
    Between.m_Yaw = Turn(From.m_YawRange, From.m_Yaw, To.m_YawRange, To.m_Yaw);
    Between.m_Distance = std::lerp(From.m_Distance, To.m_Distance, Part);
    Between.m_View = std::lerp(From.m_View, To.m_View, Part);

    // Retail takes the height for an angle here and turns it into radians, so that hardly any of it is left. As in retail.
    Between.m_TargetHeight = std::lerp(From.m_TargetHeight, To.m_TargetHeight, Part) * kRadiansPerDegree;

    Free.UseStatus(Between, LerpOption::ByRate(kRate), LerpOption::ByRate(kLimitRate));
    m_Number = Part > kMiddle ? m_Path->m_To : m_Path->m_From;
}

void LevelCameras::SetFreeDirection(int32_t Number, float Seconds, bool Turns, bool ToNearerSide)
{
    static constexpr float kLastRate = 0.04f;

    LerpOption Option = CameraManager::MakeOption(Seconds);
    Option.m_Rate = kLastRate;
    SetFreeDirection(Number, Option, Turns, ToNearerSide);
}

void LevelCameras::SetFreeDirection(int32_t Number, const LerpOption& Option, bool Turns, bool ToNearerSide)
{
    static constexpr float kQuarterTurn = 90.0f * kRadiansPerDegree;
    static constexpr float kHalfTurn = 180.0f * kRadiansPerDegree;

    CSnowCamera& Free = CSnowCamera::GetInstance();
    const CameraStatus& Status = GetStatus(Number);
    ChangeStatus(Number, Option, CameraBlend::ByTarget);

    if (Status.m_Kind == CameraStatus::Kind::Free && Turns)
    {
        const float Yaw = Status.m_Yaw * kRadiansPerDegree;
        const bool IsFar = std::fabs(std::remainder(Yaw - Free.GetYaw(), 2.0f * kHalfTurn)) > kQuarterTurn;
        Free.TurnTo(IsFar && ToNearerSide ? Yaw + kHalfTurn : Yaw, Option);
    }
}
