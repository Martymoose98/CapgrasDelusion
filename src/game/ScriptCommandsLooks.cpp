#include <cmath>
#include <numbers>
#include <optional>

#include "game/CCamera.h"
#include "game/CRailCamera.h"
#include "game/CScriptCamera.h"
#include "game/CSnowCamera.h"
#include "game/LevelCameras.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"
#include "game/ScriptNatives.h"

/** @brief Commands that say where the camera looks: along a way of its own, at somebody, or how the one behind the player is turned. */

using tp::K_MATH::CVector;
using ScriptLook = CSnowCamera::ScriptLook;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static CVector GetVector(const ScriptCall& Call, size_t First) noexcept
{
    return { Call.GetFloat(First), Call.GetFloat(First + 1), Call.GetFloat(First + 2) };
}

static float GetRadians(const ScriptCall& Call, size_t Index) noexcept { return Call.GetFloat(Index) * kRadiansPerDegree; }

/** @brief Seconds, how steep it is in the middle, from when on it goes by the rate, and that rate. */
static LerpOption GetOption(const ScriptCall& Call, size_t First) noexcept
{
    LerpOption Option = LerpOption::InTime(Call.GetFloat(First), Call.GetFloat(First + 1));
    Option.m_HandOver = Call.GetFloat(First + 2);
    Option.m_Rate = Call.GetFloat(First + 3);

    return Option;
}

static CameraBlend GetBlend(const ScriptCall& Call, size_t Index) noexcept
{
    const int32_t Kind = Call.GetInt(Index);

    return Kind == 1 || Kind == 2 ? CameraBlend::FromPicture : CameraBlend::ByTarget;
}

/** @brief One of the script's actors by the number of a group, or one that has a number of its own. */
template <bool IsUnique>
static CActor* FindActor(int32_t Number) noexcept
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    return IsUnique ? Actors.FindUnique(Number) : Actors.Find(Number);
}

/** @brief A numbered place on somebody, for the two arguments with which such commands begin. Nothing without them. */
template <bool IsUnique>
static std::optional<CVector> FindPartPlace(const ScriptCall& Call)
{
    const auto* const pActor = dynamic_cast<const CActorModelBase*>(FindActor<IsUnique>(Call.GetInt(0)));

    return pActor != nullptr
               ? std::optional(script_natives::GetPlaceOf(*pActor, Call.GetInt(1)).GetColumn(tp::K_MATH::kTranslationColumn))
               : std::nullopt;
}

// ---- the camera of a script -------------------------------------------------------------------------------------------------------------

/** @brief Its place, what it looks at, and degrees that it leans to the side. */
static CScriptCamera::View GetView(const ScriptCall& Call) noexcept
{
    static constexpr float kFullTurn = 360.0f;

    return { GetVector(Call, 0), GetVector(Call, 3), std::remainder(Call.GetFloat(6), kFullTurn) * kRadiansPerDegree };
}

static void SetScriptCameraStart(ScriptCall& Call) { CScriptCamera::GetInstance().SetStart(GetView(Call)); } // 0x140701670 (read)
static void SetScriptCameraEnd(ScriptCall& Call) { CScriptCamera::GetInstance().SetEnd(GetView(Call)); }     // 0x1407014D0 (read)

/** @brief The middle, how far from it, where on the circle it begins and how far it goes, then the same up and down. 0x1407011F0 (read). */
static void SetScriptCameraCircle(ScriptCall& Call)
{
    CScriptCamera::GetInstance().SetCircle(GetVector(Call, 0), Call.GetFloat(3), GetRadians(Call, 4), GetRadians(Call, 5),
                                           GetRadians(Call, 6), GetRadians(Call, 7));
}

/** @brief 0x140701810 (read). */
static void SetScriptCameraView(ScriptCall& Call) { CScriptCamera::GetInstance().SetFieldOfView(GetRadians(Call, 0)); }

/** @brief 0x14070A950 and 0x14070A980 (read). */
static void StartScriptCamera(ScriptCall& Call) { CScriptCamera::GetInstance().Start(Call.GetFloat(0)); }

static void StartScriptCameraSlowly(ScriptCall& Call)
{
    CScriptCamera::GetInstance().Start(Call.GetFloat(0), std::fmax(Call.GetFloat(1), 0.0f), std::fmax(Call.GetFloat(2), 0.0f));
}

/** @brief 0x1406E49A0 (read), but for its last argument, which is handed on to the manager. */
static void ChangeCameraOnly(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeOnly(static_cast<LevelCameras::Which>(Call.GetInt(0)), Call.GetFloat(1), GetBlend(Call, 2));
}

// ---- on a rail --------------------------------------------------------------------------------------------------------------------------

/** @brief The rail, seconds until the picture is there, and how it goes. 0x1406E5880 (read). */
static void ChangeRail(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeRail(Call.GetInt(0), CameraManager::MakeOption(Call.GetFloat(1)), GetBlend(Call, 2));
}

/** @brief The same, and the camera of a file whose way takes the place of the rail. 0x1406E5920 and 0x1406E59E0 (read). */
static void ChangeRailWithWay(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeRail(Call.GetInt(0), CameraManager::MakeOption(Call.GetFloat(1)), GetBlend(Call, 2),
                                           static_cast<uint32_t>(Call.GetInt(3)));
}

static void ChangeRailWithWayAndOption(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeRail(Call.GetInt(0), GetOption(Call, 3), GetBlend(Call, 1), static_cast<uint32_t>(Call.GetInt(2)));
}

/** @brief For the one that is shown. 0x140700FD0 (read). */
static void SetRailSlow(ScriptCall& Call)
{
    for (size_t Index = 0; Index < CRailCamera::kCount; ++Index)
    {
        if (CameraManager::GetInstance().IsActive(CRailCamera::Get(Index)))
        {
            CRailCamera::Get(Index).SetSlowSeconds(Call.GetFloat(0));
        }
    }
}

// ---- it looks at somebody or something --------------------------------------------------------------------------------------------------

/**
 * @brief Whom, and which place on them, then maybe the row of game_camera_param.bxon, then maybe the way there. It counts from
 * _ChangeCamera(4) on. 0x1406FCD30, 0x1406FD760, 0x1406FD4C0 and 0x1406FD940 (read).
 */
template <bool IsUnique, bool HasRow, bool HasWay>
static void LookAtActor(ScriptCall& Call)
{
    if (const CActor* const pActor = FindActor<IsUnique>(Call.GetInt(0)))
    {
        ScriptLook Look = { .m_Kind = ScriptLook::Kind::LookAt, .m_Target = { pActor->GetHandle(), Call.GetInt(1), true } };
        Look.m_Row = HasRow ? Call.GetText(2) : "";
        Look.m_Way = HasWay ? std::optional(GetOption(Call, 3)) : std::nullopt;
        CSnowCamera::GetInstance().SetScriptLook(Look);
    }
}

/** @brief The same for a place in the world. 0x1406FCEA0, 0x1406FD2E0 and 0x1406FD020 (read). */
template <bool HasRow, bool HasWay>
static void LookAtPlace(ScriptCall& Call)
{
    ScriptLook Look = { .m_Kind = ScriptLook::Kind::LookAt };
    Look.m_Target.m_Place = GetVector(Call, 0);
    Look.m_Row = HasRow ? Call.GetText(3) : "";
    Look.m_Way = HasWay ? std::optional(GetOption(Call, 4)) : std::nullopt;
    CSnowCamera::GetInstance().SetScriptLook(Look);
}

/** @brief Whom, which place, and metres over it; the other four are for a camera of 2010 that is off. 0x1406FB4E0 (read). */
static void LookAtLargeEnemy(ScriptCall& Call)
{
    if (const CActor* const pActor = FindActor<false>(Call.GetInt(0)))
    {
        CSnowCamera::GetInstance().SetScriptLook({ .m_Kind = ScriptLook::Kind::Grapple,
                                                   .m_Target = { pActor->GetHandle(), Call.GetInt(1), true },
                                                   .m_Offset = { 0.0f, Call.GetFloat(2), 0.0f } });
    }
}

// ---- how the one behind the player is turned --------------------------------------------------------------------------------------------

/** @brief Degrees in the world, left and down. 0x1406FA7A0 (read). */
static void SetAngle(ScriptCall& Call)
{
    static constexpr float kRate = 0.1f;

    CSnowCamera::GetInstance().TurnToAngles(GetRadians(Call, 0), GetRadians(Call, 1), LerpOption::ByRate(kRate), true);
}

/** @brief Along a way from one place to another, then a number that is not looked at, and how it gets there. 0x1406FAA20 (read). */
static void SetDirectionAlong(ScriptCall& Call)
{
    static constexpr float kAtOnce = 1e-5f;

    const CVector Way = GetVector(Call, 3) - GetVector(Call, 0);
    const LerpOption Option = GetOption(Call, 7);
    CSnowCamera& Camera = CSnowCamera::GetInstance();
    Camera.TurnToAngles(CCamera::GetYawOf(Way), CCamera::GetPitchOf(Way), Option, false);

    if (Option.m_Seconds <= kAtOnce)
    {
        Camera.Settle();
    }
}

/** @brief Begins again, and stands at once as these angles say. 0x1406F2140 (read). */
static void BeginAtAngle(ScriptCall& Call)
{
    CSnowCamera& Camera = CSnowCamera::GetInstance();
    Camera.BeginAgain();
    Camera.Settle();
    Camera.TurnToAngles(GetRadians(Call, 0), GetRadians(Call, 1), LerpOption::InTime(0.0f, 0.0f), false);
    Camera.Settle();
}

/** @brief The same, so many degrees from behind the player. 0x1406F30A0 (read). */
static void BeginBehind(ScriptCall& Call)
{
    CSnowCamera& Camera = CSnowCamera::GetInstance();
    Camera.BeginAgain();
    Camera.Settle();
    Camera.TurnFromBehind(GetRadians(Call, 0), GetRadians(Call, 1), LerpOption::InTime(0.0f, 0.0f));
    Camera.Settle();
}

/** @brief Towards a place on somebody, and degrees to the left and down from there. 0x1406F2450 and 0x1406F25B0 (read). */
template <bool IsUnique>
static void BeginTowardsActor(ScriptCall& Call)
{
    if (const std::optional<CVector> Place = FindPartPlace<IsUnique>(Call))
    {
        CSnowCamera::GetInstance().BeginTowards(*Place, GetRadians(Call, 2), GetRadians(Call, 3));
    }
}

/** @brief 0x1406F2700 (read). */
static void BeginTowardsPlace(ScriptCall& Call)
{
    CSnowCamera::GetInstance().BeginTowards(GetVector(Call, 0), GetRadians(Call, 3), GetRadians(Call, 4));
}

/** @brief The same, but it turns there: then how, whether the hands may end it, and whether they are held first. 0x1406F3530 (read). */
static void TurnTowardsActor(ScriptCall& Call)
{
    if (const std::optional<CVector> Place = FindPartPlace<false>(Call))
    {
        CSnowCamera::GetInstance().TurnTowards(*Place, GetRadians(Call, 2), GetRadians(Call, 3), GetOption(Call, 4), Call.GetInt(8) > 0,
                                               Call.GetInt(9) > 0);
    }
}

/** @brief 0x1406F39E0 (read). */
static void TurnTowardsPlace(ScriptCall& Call)
{
    CSnowCamera::GetInstance().TurnTowards(GetVector(Call, 0), GetRadians(Call, 3), GetRadians(Call, 4), GetOption(Call, 5),
                                           Call.GetInt(9) > 0, Call.GetInt(10) > 0);
}

// ---- how it follows ---------------------------------------------------------------------------------------------------------------------

/** @brief Metres more, and how it gets there. 0x1406FAF20 and 0x1406F2EE0 (read). */
static void SetDistanceOffset(ScriptCall& Call) { CSnowCamera::GetInstance().SetScriptDistance(Call.GetFloat(0), GetOption(Call, 1)); }
static void ResetDistanceOffset(ScriptCall& Call) { CSnowCamera::GetInstance().EndScriptDistance(GetOption(Call, 0)); }

/** @brief How these two go to their goal in some seconds. */
static LerpOption GetFollowOption(float Seconds) noexcept
{
    static constexpr float kCurve = 0.15f;
    static constexpr float kHandOver = 0.9f;
    static constexpr float kLastRate = 0.06f;

    LerpOption Option = LerpOption::InTime(Seconds, kCurve);
    Option.m_HandOver = kHandOver;
    Option.m_Rate = kLastRate;

    return Option;
}

/** @brief And back, at once if the script wants that. */
static LerpOption GetEndOption(const ScriptCall& Call) noexcept
{
    static constexpr float kRate = 0.1f;

    return LerpOption::ByRate(Call.GetInt(0) > 0 ? 1.0f : kRate);
}

/** @brief From one rate to another in some seconds. 0x1406F81C0 and 0x1406F1ED0 (read). */
static void SetFollowRate(ScriptCall& Call)
{
    CSnowCamera::GetInstance().SetScriptFollowRate(Call.GetFloat(0), Call.GetFloat(1), GetFollowOption(Call.GetFloat(2)));
}

static void ResetFollowRate(ScriptCall& Call) { CSnowCamera::GetInstance().EndScriptFollowRate(GetEndOption(Call)); }

/** @brief Metres, in some seconds. 0x1406F8050 and 0x1406F1D20 (read). */
static void SetLag(ScriptCall& Call)
{
    CSnowCamera::GetInstance().SetScriptLag(Call.GetFloat(0), GetFollowOption(Call.GetFloat(1)));
}

static void ResetLag(ScriptCall& Call) { CSnowCamera::GetInstance().EndScriptLag(GetEndOption(Call)); }

/** @brief Whether the hands turn it to the side, and up and down. 0x1406FB0D0 (read). */
static void SetHandsRates(ScriptCall& Call)
{
    CSnowCamera::GetInstance().SetScriptHandsRates(Call.GetFloat(0) > 0.0f ? 1.0f : 0.0f, Call.GetFloat(1) > 0.0f ? 1.0f : 0.0f);
}

/** @brief 0x1406FB160 and 0x1406F3190 (read). */
static void SetHighestTarget(ScriptCall& Call) { CSnowCamera::GetInstance().SetHighestTarget(Call.GetFloat(0)); }
static void ResetHighestTarget(ScriptCall&) { CSnowCamera::GetInstance().SetHighestTarget({}); }

/** @brief 0x1406FE9A0 and 0x1406F33C0 (read). */
static void SetFarthest(ScriptCall& Call) { CSnowCamera::GetInstance().SetFarthest(Call.GetFloat(0)); }
static void ResetFarthest(ScriptCall&) { CSnowCamera::GetInstance().SetFarthest({}); }

/** @brief Its changes are at their end at once, if it is the one that is shown. 0x1406E9900 (read). */
static void ForceEndOfLerps(ScriptCall&)
{
    CSnowCamera& Camera = CSnowCamera::GetInstance();

    if (CameraManager::GetInstance().IsActive(Camera))
    {
        Camera.Settle();
    }
}

/** @brief The way from another camera to it is at its end at once. 0x1406E9840 (read). */
static void ForceEndOfChange(ScriptCall&)
{
    if (CameraManager::GetInstance().IsActive(CSnowCamera::GetInstance()))
    {
        CameraManager::GetInstance().FinishChange();
    }
}

// ---- where it is ------------------------------------------------------------------------------------------------------------------------

/** @brief Of the picture, also between two cameras. 0x1406EA5F0, 0x1406EA660 and 0x1406EA6D0 (read). */
template <float CVector::*Axis>
static void GetCameraPosition(ScriptCall& Call)
{
    Call.Answer(CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn).*Axis);
}

/** @brief Degrees to the left. 0x1406EA780 (read). */
static void GetCameraYaw(ScriptCall& Call)
{
    const CVector Forward = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Call.Answer(CCamera::GetYawOf(Forward) / kRadiansPerDegree);
}

/** @brief 0x1406ED0B0 (read). */
static void IsFreeCamera(ScriptCall& Call)
{
    Call.Answer(CameraManager::GetInstance().IsActive(CSnowCamera::GetInstance()) ? 1 : 0);
}

std::span<const ScriptCommand> GetLookCommands(void) noexcept
{
    static constexpr ScriptCommand kCommands[] = {
        { "_ChangeCamera2", &ChangeCameraOnly },
        { "_SetScriptCameraCircular", &SetScriptCameraCircle },
        { "_SetScriptCameraEnd", &SetScriptCameraEnd },
        { "_SetScriptCameraStart", &SetScriptCameraStart },
        { "_SetScriptCameraStatus", &SetScriptCameraView },
        { "_StartScriptCamera", &StartScriptCamera },
        { "_StartScriptCameraEasing", &StartScriptCameraSlowly },

        { "_ChangeRail", &ChangeRail },
        { "_ChangeRailWithEmtPath", &ChangeRailWithWay },
        { "_ChangeRailWithEmtPathAndLerpParam", &ChangeRailWithWayAndOption },
        { "_SetRailCameraTargetLockSec", &SetRailSlow },

        { "_SetGrappleCamera", &LookAtLargeEnemy },
        { "_SetLookAtCamera", &LookAtActor<false, false, false> },
        { "_SetLookAtCameraWithLerpParam", &LookAtActor<false, true, true> },
        { "_SetLookAtCameraWithParamKey", &LookAtActor<false, true, false> },
        { "_SetLookAtCameraToWorld", &LookAtPlace<false, false> },
        { "_SetLookAtCameraToWorldWithLerpParam", &LookAtPlace<true, true> },
        { "_SetLookAtCameraToWorldWithParamKey", &LookAtPlace<true, false> },
        { "_SetLookAtUniqueActorCamera", &LookAtActor<true, false, false> },

        { "_ResetFreeCameraDirectionAngle", &BeginAtAngle },
        { "_ResetFreeCameraDirectionToActor", &BeginTowardsActor<false> },
        { "_ResetFreeCameraDirectionToUniqueActor", &BeginTowardsActor<true> },
        { "_ResetFreeCameraDirectionToWorld", &BeginTowardsPlace },
        { "_ResetFreeCameraSimple", &BeginBehind },
        { "_RotateFreeCameraToActor", &TurnTowardsActor },
        { "_RotateFreeCameraToWorld", &TurnTowardsPlace },
        { "_SetFreeCameraAngle", &SetAngle },
        { "_SetFreeCameraDirectionFixed", &SetDirectionAlong },

        { "_ForceStopCameraChangeLerp", &ForceEndOfChange },
        { "_ForceStopFreeCameraParamLerp", &ForceEndOfLerps },
        { "_ResetCameraTargetLerpLimitDistance", &ResetLag },
        { "_ResetCameraTargetLerpRate", &ResetFollowRate },
        { "_ResetFreeCameraDistanceOffset", &ResetDistanceOffset },
        { "_ResetFreeCameraTargetHeightLimit", &ResetHighestTarget },
        { "_ResetOffsetedCameraDistanceLimit", &ResetFarthest },
        { "_SetCameraTargetLerpLimitDistance", &SetLag },
        { "_SetCameraTargetLerpRate", &SetFollowRate },
        { "_SetFreeCameraDistanceOffset", &SetDistanceOffset },
        { "_SetFreeCameraInputRotateSpeedRate", &SetHandsRates },
        { "_SetFreeCameraTargetHeightLimit", &SetHighestTarget },
        { "_SetOffsetedCameraDistanceLimit", &SetFarthest },

        { "_GetCameraPosX", &GetCameraPosition<&CVector::m_X> },
        { "_GetCameraPosY", &GetCameraPosition<&CVector::m_Y> },
        { "_GetCameraPosZ", &GetCameraPosition<&CVector::m_Z> },
        { "_GetCameraYaw", &GetCameraYaw },
        { "_IsFreeCamera", &IsFreeCamera },
    };

    return kCommands;
}
