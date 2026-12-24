#include <cmath>
#include <cstring>
#include <functional>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CActorDoor.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorPartner.h"
#include "game/CFixPositionCamera.h"
#include "game/CGameTask.h"
#include "game/CSnowCamera.h"
#include "game/CScriptMan.h"
#include "game/CPathCamera.h"
#include "game/CPointPathCamera.h"
#include "game/CRailCamera.h"
#include "game/CameraShaker.h"
#include "game/LevelCameras.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptCommands.h"
#include "game/ScriptScenes.h"

/** @brief Commands about the camera, and those that make the player do something or keep them from it. */

using snow::ActorPlayable;
using snow::ScriptAction;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static std::function<void(void)> GetFunction(ScriptCall& Call, size_t Index) { return ScriptCallbacks::MakeRequest(Call.GetText(Index)); }

// ---- the camera -------------------------------------------------------------------------------------------------------------------------

/** @brief 0, or 1 and 2, which are the same (0x140343330, read). */
static CameraBlend GetBlend(const ScriptCall& Call, size_t Index) noexcept
{
    const int32_t Kind = Call.GetInt(Index);

    return Kind == 1 || Kind == 2 ? CameraBlend::FromPicture : CameraBlend::ByTarget;
}

/** @brief Seconds, how steep it is in the middle, from when on it goes by the rate, and that rate. */
static LerpOption GetOption(const ScriptCall& Call, size_t First) noexcept
{
    LerpOption Option = LerpOption::InTime(Call.GetFloat(First), Call.GetFloat(First + 1));
    Option.m_HandOver = Call.GetFloat(First + 2);
    Option.m_Rate = Call.GetFloat(First + 3);

    return Option;
}

/** @brief 0x1406E4B50 (read). */
static void ChangeCamera(ScriptCall& Call)
{
    LevelCameras::GetInstance().Change(static_cast<LevelCameras::Which>(Call.GetInt(0)), Call.GetFloat(1), GetBlend(Call, 2));
}

/** @brief 0x1406E5040 (read). */
static void ChangeCameraWithOption(ScriptCall& Call)
{
    LevelCameras::GetInstance().Change(static_cast<LevelCameras::Which>(Call.GetInt(0)), GetOption(Call, 2), GetBlend(Call, 1));
}

/** @brief 0x1406E4E70 (read). */
static void ChangeStatus(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeStatus(Call.GetInt(0), Call.GetFloat(1), GetBlend(Call, 2));
}

/** @brief 0x1406E4F10 (its arguments as in 0x1406E5040: inferred). */
static void ChangeStatusWithOption(ScriptCall& Call)
{
    LevelCameras::GetInstance().ChangeStatus(Call.GetInt(0), GetOption(Call, 2), GetBlend(Call, 1));
}

/** @brief From one place at another. 0x1406F93E0 (read); it is not shown before _ChangeCamera. */
static void SetFixedCamera(ScriptCall& Call)
{
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    Camera.SetPlace({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
    Camera.LookAtPlace({ Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) });
}

/** @brief From a place at the player, or at one of the script's actors, so high over their feet. 0x1406F9A40 and 0x1406F95A0 (read). */
template <bool IsPlayer>
static void SetFixedCameraToActor(ScriptCall& Call)
{
    const CActor* const pActor =
        IsPlayer ? ScriptActors::GetInstance().FindUnique(ScriptActors::kPlayer) : ScriptActors::GetInstance().Find(Call.GetInt(3));

    if (pActor != nullptr)
    {
        CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
        Camera.SetPlace({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
        Camera.LookAt(*pActor, Call.GetFloat(IsPlayer ? 3 : 4));
    }
}

/** @brief From a place at the player, whom it follows only in part, on the line to another place. 0x1406F9B60 (read). */
static void SetFixedCameraToPlayerInPart(ScriptCall& Call)
{
    const CActor* const pPlayer = ScriptActors::GetInstance().FindUnique(ScriptActors::kPlayer);
    const CVector Middle = { Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) };
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    Camera.SetPlace({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });

    if (pPlayer != nullptr)
    {
        Camera.LookAtInPart(*pPlayer, Call.GetFloat(6), Middle, { Call.GetFloat(7), Call.GetFloat(8), Call.GetFloat(9) });
    }
    else
    {
        Camera.LookAtPlace(Middle);
    }
}

/**
 * @brief From behind the player, seen from a place: so many metres farther away than they are, turned by some degrees round that place, and
 * so high over their feet. In 0x1406FA410 and 0x1406F96F0 (read).
 */
static void LookPastPlayer(const CVector& Goal, float Height, float Degrees, float Farther)
{
    const CActor* const pPlayer = ScriptActors::GetInstance().FindUnique(ScriptActors::kPlayer);

    if (pPlayer == nullptr)
    {
        return;
    }

    const CVector From = pPlayer->GetPosition();
    const CVector Way = { From.m_X - Goal.m_X, 0.0f, From.m_Z - Goal.m_Z };
    const float Yaw = std::atan2(Way.m_X, Way.m_Z) + Degrees * kRadiansPerDegree;
    const float Distance = tp::K_MATH::GetLength(Way) + Farther;

    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    Camera.SetPlace({ Goal.m_X + std::sin(Yaw) * Distance, From.m_Y + Height, Goal.m_Z + std::cos(Yaw) * Distance });
    Camera.LookAtPlace(Goal);
}

/** @brief A place in the world, the height, the angle and the metres. 0x1406FA410 (read). */
static void SetFixedCameraPastPlayer(ScriptCall& Call)
{
    LookPastPlayer({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) }, Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5));
}

/** @brief Somebody, and how high over their feet it looks at; then as above. 0x1406F96F0, and for people 0x1406F9F40 (read). */
template <bool IsUnique>
static void SetFixedCameraPastPlayerToActor(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();
    const CActor* const pActor = IsUnique ? Actors.FindUnique(Call.GetInt(0)) : Actors.Find(Call.GetInt(0));

    if (pActor != nullptr)
    {
        const CVector Goal = pActor->GetPosition() + CVector{ 0.0f, Call.GetFloat(1), 0.0f };
        LookPastPlayer(Goal, Call.GetFloat(2), Call.GetFloat(3), Call.GetFloat(4));
    }
}

/** @brief The fixed camera takes the place of the one that is seen. 0x1406FA330 (read). */
static void SetFixedCameraHere(ScriptCall&)
{
    const tp::K_MATH::CMatrix& Now = CameraManager::GetInstance().GetMatrix();
    const CVector From = Now.GetColumn(tp::K_MATH::kTranslationColumn);
    CFixPositionCamera& Camera = CFixPositionCamera::GetInstance();
    Camera.SetPlace(From);
    Camera.LookAtPlace(From + Now.GetColumn(tp::K_MATH::kForwardColumn));
}

/** @brief 0x1406F7440 and 0x1406F7470 (read). */
static void SetCollides(ScriptCall& Call) { CameraManager::GetInstance().SetCollides(Call.GetInt(0) != 0); }
static void SetSecondsWithoutWalls(ScriptCall& Call) { CameraManager::GetInstance().SetSecondsWithoutWalls(Call.GetFloat(0)); }

/** @brief 0x1406F79C0 (read). */
static void SetPath(ScriptCall& Call)
{
    LevelCameras::GetInstance().SetPath(Call.GetInt(0), Call.GetInt(1), { Call.GetFloat(2), Call.GetFloat(3), Call.GetFloat(4) },
                                        { Call.GetFloat(5), Call.GetFloat(6), Call.GetFloat(7) });
}

static void ResetPath(ScriptCall&) { LevelCameras::GetInstance().ResetPath(); }

/** @brief 0x1406F20B0 (read). */
static void ResetFreeCamera(ScriptCall&) { CSnowCamera::GetInstance().BeginAgain(); }

/** @brief 0x1406F31B0 (read): degrees to the left and down from where it would be. */
static void ResetFreeCameraWithAngles(ScriptCall& Call)
{
    CSnowCamera& Camera = CSnowCamera::GetInstance();
    Camera.BeginAgain();
    Camera.TurnFromBehind(Call.GetFloat(0) * kRadiansPerDegree, Call.GetFloat(1) * kRadiansPerDegree, GetOption(Call, 2));
}

/** @brief From one place at another, as if it had stood there and looked so. 0x1406F2260 (read). */
static void ResetFreeCameraAlong(ScriptCall& Call)
{
    const CVector From = { Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) };
    const CVector To = { Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) };
    CSnowCamera& Camera = CSnowCamera::GetInstance();

    Camera.BeginAgain();
    Camera.LookAlong(To - From);
}

/**
 * @brief The camera goes along a way of the map while something is told: its number, seconds until it is there, a function for its end, and
 * one number more that changes nothing. 0x1406E44A0 (read), but for the finer detail that the picture has meanwhile. What stands under the
 * numbers 2 and 12 at 0x1411595C0 is inferred from the files: as many frames as the scripts wait for.
 */
static void BeginIntroductionWith(ScriptCall& Call, const std::optional<LerpOption>& Option)
{
    static constexpr int32_t kFile = 2;
    static constexpr int32_t kOtherFile = 12;
    static constexpr int32_t kOfOtherFile = 10; // from this number on

    const int32_t Number = Call.GetInt(0);
    const bool IsOther = Number >= kOfOtherFile;
    const auto Way = ScriptScenes::GetInstance().FindCamera(IsOther ? kOtherFile : kFile,
                                                            static_cast<uint32_t>(IsOther ? Number - kOfOtherFile : Number));
    CPathCamera& Camera = CPathCamera::GetInstance();

    if (!Camera.SetPath(Way))
    {
        capgras::Log("the map has no way %d for a camera", Number);
        return;
    }

    Camera.SetPlace({});
    Camera.StartAlone(1.0f, GetFunction(Call, 2));
    Camera.Calculate(true, 0.0f);
    CameraManager::GetInstance().Add(Camera);

    if (Option)
    {
        CameraManager::GetInstance().SetActive(Camera, *Option, CameraBlend::FromPicture);
    }
    else
    {
        CameraManager::GetInstance().SetActive(Camera, Call.GetFloat(1), CameraBlend::FromPicture);
    }
}

static void BeginIntroduction(ScriptCall& Call) { BeginIntroductionWith(Call, std::nullopt); }

/** @brief And how it gets there. 0x1406E46B0 (read). */
static void BeginIntroductionWithOption(ScriptCall& Call)
{
    LerpOption Option = LerpOption::InTime(Call.GetFloat(1), Call.GetFloat(3));
    Option.m_HandOver = Call.GetFloat(4);
    Option.m_Rate = Call.GetFloat(5);
    BeginIntroductionWith(Call, Option);
}

/** @brief A way that belongs to no map, from the place where it shall begin. 0x140343870 (read). */
static void GoAlongSharedWay(int32_t Number, float BlendSeconds, const CMatrix& Place, std::function<void(void)> OnEnd)
{
    CPathCamera& Camera = CPathCamera::GetInstance();

    if (!Camera.SetPath(ScriptScenes::GetInstance().FindSharedCamera(Number)))
    {
        capgras::Log("there is no way %d for a camera", Number);
        return;
    }

    Camera.SetPlace(Place);
    Camera.StartAlone(1.0f, std::move(OnEnd));
    Camera.Calculate(true, 0.0f);
    CameraManager::GetInstance().Add(Camera);
    CameraManager::GetInstance().SetActive(Camera, BlendSeconds, CameraBlend::FromPicture);
}

/** @brief From where the player stands, and as they look. 0x140709580 (read), but for what it does to who speaks over the radio. */
static void StartSharedWayAtPlayer(ScriptCall& Call)
{
    if (const CActor* const pPlayer = ScriptActors::GetInstance().FindUnique(ScriptActors::kPlayer))
    {
        GoAlongSharedWay(Call.GetInt(0), Call.GetFloat(1), pPlayer->GetMatrix(), GetFunction(Call, 2));
    }
}

/** @brief From a place, turned by so many degrees. 0x1407096D0 (read). */
static void StartSharedWay(ScriptCall& Call)
{
    CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(5) * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(2), Call.GetFloat(3), Call.GetFloat(4) });
    GoAlongSharedWay(Call.GetInt(0), Call.GetFloat(1), Place, GetFunction(Call, 6));
}

/** @brief The one that goes from point to point goes on no more. 0x14070B7C0 with 0x14033FC90 (read). */
static void StopPointWay(ScriptCall&)
{
    if (CPointPathCamera& Camera = CPointPathCamera::GetInstance(); CameraManager::GetInstance().IsActive(Camera))
    {
        Camera.Stop();
    }
}

/** @brief How fast the fixed camera turns after whom it watches; without the first one at once. 0x1406F9540 with 0x140341030 (read). */
static void SetFixedCameraLag(ScriptCall& Call)
{
    CFixPositionCamera::GetInstance().SetLookRate(Call.GetInt(0) != 0 ? std::optional(Call.GetFloat(1)) : std::nullopt);
}

/** @brief 0x1406E93B0 (read). */
static void GoOnFromCameraBefore(ScriptCall&)
{
    const CCamera* const pBefore = CameraManager::GetInstance().GetBefore();
    CSnowCamera& Camera = CSnowCamera::GetInstance();

    if (pBefore != nullptr && pBefore != &Camera)
    {
        Camera.GoOnFrom(*pBefore);
    }
}

/** @brief 0x1406FA960 (read). */
static void SetFreeCameraDirection(ScriptCall& Call)
{
    LevelCameras::GetInstance().SetFreeDirection(Call.GetInt(0), Call.GetFloat(1), Call.GetInt(2) == 0, Call.GetInt(3) != 0);
}

/** @brief 0x1406FADC0 (read). */
static void SetFreeCameraDirectionWithOption(ScriptCall& Call)
{
    LevelCameras::GetInstance().SetFreeDirection(Call.GetInt(0), GetOption(Call, 1), Call.GetInt(5) == 0, Call.GetInt(6) != 0);
}

/** @brief For the camera that stands, number 1 of _ChangeCamera, or for both on rails, number 6; no other has a lever. */
template <typename Change>
static void ChangeLevers(int32_t Camera, const Change& Do)
{
    static constexpr int32_t kFixed = 1;
    static constexpr int32_t kRails = 6;

    if (Camera == kFixed)
    {
        Do(CFixPositionCamera::GetInstance().GetLever());
    }
    else if (Camera == kRails)
    {
        for (size_t Index = 0; Index < CRailCamera::kCount; ++Index)
        {
            Do(CRailCamera::Get(Index).GetLever());
        }
    }
}

/** @brief 0x1406F74A0 (read): whether the player's hands turn that camera a little. */
static void SetLeverMode(ScriptCall& Call)
{
    const int32_t Mode = Call.GetInt(1);

    if (Mode == 0 || Mode == 1)
    {
        ChangeLevers(Call.GetInt(0), [Mode](CameraLever& Lever) { Lever.SetOn(Mode != 0); });
    }
}

/** @brief 0x1406F75E0 (read): how far, to the sides and up and down. */
static void SetLeverRange(ScriptCall& Call)
{
    ChangeLevers(Call.GetInt(0), [&Call](CameraLever& Lever) { Lever.SetRates(Call.GetFloat(1), Call.GetFloat(2)); });
}

/** @brief 0x1406E5B70 (read). */
static void ClearLeverRange(ScriptCall& Call)
{
    ChangeLevers(Call.GetInt(0), [](CameraLever& Lever) { Lever.SetRates(1.0f, 1.0f); });
}

// ---- what the player does ---------------------------------------------------------------------------------------------------------------

static ActorPlayable* GetPlayer(void) noexcept { return snow::PlayableManager::GetInstance().GetPlayer(); }

/** @brief 0x140706CA0 (read). */
static void ShakeCameraByName(ScriptCall& Call) { camera_shaker::GetInstance().ShakeByName(Call.GetText(0), ShakeLayer::ScriptKey); }

/** @brief Amplitude, speed, seconds, bend, far and near: 0x140706CE0 (read). The distances count for nothing, as nobody says from where. */
static void ShakeSelf(ScriptCall& Call)
{
    if (GetPlayer() == nullptr)
    {
        return;
    }

    camera_shaker::Entry Row;
    Row.m_Param.m_Place = { Call.GetFloat(2), Call.GetFloat(1), Call.GetFloat(3), { Call.GetFloat(0), Call.GetFloat(0), 0.0f } };
    Row.m_Param.m_Turn = {};
    Row.m_Far = Call.GetFloat(4);
    Row.m_Near = Call.GetFloat(5);
    camera_shaker::GetInstance().ShakeBy(Row, ShakeLayer::Script);
}

/** @brief 0x140706C40 (read). */
static void ShakeByMotion(ScriptCall&)
{
    capgras::NotBuilt(0x1403466D0, "the motions of the camera that the program holds itself (_ShakeCamera)");
}

static void StopShake(ScriptCall& Call)
{
    CameraManager::GetInstance().GetShakes().Stop(ShakeLayer::ScriptKey, Call.GetFloat(0));
}                                                                                           // 0x14070B880
static void StopShakes(ScriptCall&) { CameraManager::GetInstance().GetShakes().StopAll(); } // 0x14070B8B0

/** @brief 0x1406FEE90 (read). Nothing happens while a scene is shown; that is not built. */
static void ResetStatus(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->ResetStatus();
    }
}

/** @brief 0x1406CA8A0 (read). @param Now whether the way that it has now ends with it, or only in the air */
static void ReserveStatus(snow::StatusReserve What, int32_t Now)
{
    static constexpr int32_t kStops = 1;
    static constexpr int32_t kStopsInAir = 2;

    ActorPlayable* const pPlayer = GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    pPlayer->ReserveStatus(What);

    if (Now == kStops || (Now == kStopsInAir && pPlayer->IsInAir()))
    {
        pPlayer->StopMoving();
    }
}

/** @brief 0x1406FEF00 and 0x1406FEF40 (read). */
template <int32_t Now>
static void ReserveStatus(ScriptCall&)
{
    ReserveStatus(snow::StatusReserve::GoesOn, Now);
}

/** @brief 0x1406FEF80 (read). */
static void ReserveStatusWithOption(ScriptCall& Call)
{
    static constexpr int32_t kOptions = 3;
    const int32_t Option = Call.GetInt(0);

    if (Option >= 0 && Option < kOptions)
    {
        ReserveStatus(static_cast<snow::StatusReserve>(Option + 1), Call.GetInt(1));
    }
}

/** @brief 0x1406E4970 (read). */
static void CancelReservedStatus(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->ReserveStatus(snow::StatusReserve::None);
    }
}

/** @brief 0x14070C310 (read), but for a weapon that is put away meanwhile: no longer than six seconds. */
static bool WaitForStatus(ScriptCall& Call)
{
    static constexpr float kPatience = 6.0f;

    const ActorPlayable* const pPlayer = GetPlayer();
    const float Left = Call.m_State.m_Step == ScriptState::kStart ? kPatience : Call.m_Kept[0].GetFloat();
    Call.m_State.m_Step = 1;
    Call.m_Kept[0].Set(Left - CScriptMan::GetInstance().GetDeltaSeconds());

    return pPlayer != nullptr && pPlayer->IsStatusReserved() && Left > 0.0f;
}

/** @brief 0x140706EE0 and 0x140706ED0 (read). */
template <bool IsSideView>
static void SetSideView(ScriptCall&)
{
    CGameTask::GetInstance().SetSideView(IsSideView);
}

/** @brief 0x1406F40B0 (read): any number but 1 and 2 is 0. */
static void SetActionMode(ScriptCall& Call)
{
    using snow::ActionMode;

    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        const auto Mode = static_cast<ActionMode>(Call.GetInt(0));
        pPlayer->SetActionMode(Mode == ActionMode::Room || Mode == ActionMode::Other ? Mode : ActionMode::Field);
    }
}

/** @brief The pace, an angle in the world in degrees, a number that is not looked at, and a function for its end. 0x140709E80 (read). */
static void StartAutoWalk(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        const auto Pace = static_cast<snow::AutoWalk::Pace>(Call.GetInt(0));
        pPlayer->StartAutoWalk(Call.GetFloat(1) * kRadiansPerDegree, Pace, GetFunction(Call, 3));
    }
}

/** @brief The pace, a place, a number that is not looked at, and the function. 0x140709D30 (read). */
static void StartAutoWalkTo(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        const auto Pace = static_cast<snow::AutoWalk::Pace>(Call.GetInt(0));
        pPlayer->StartAutoWalkTo({ Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) }, Pace, GetFunction(Call, 5));
    }
}

/** @brief 0x1406E8B20 (read). */
static void StopAutoWalk(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->StopAutoWalk();
    }
}

/** @brief 0x1406EFAC0 (read). */
static void SetGoesAlongPicture(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetGoesAlongPicture(Call.GetInt(0) != 0);
    }
}

/** @brief For the player what it says: 0x1406CC460. People hear it as a message to their states. Others are done at once, which is ours. */
static void Act(ScriptCall& Call, ScriptAction Action)
{
    CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));

    if (auto* const pPlayer = dynamic_cast<ActorPlayable*>(pActor))
    {
        pPlayer->DoForScript(std::move(Action));
        return;
    }

    if (auto* const pVehicle = dynamic_cast<CActorVehicle*>(pActor))
    {
        pVehicle->DoForScript(Action);
        return;
    }

    if (auto* const pPartner = dynamic_cast<CActorPartner*>(pActor))
    {
        pPartner->DoForScript(std::move(Action));
        return;
    }

    if (pActor != nullptr && Action.m_OnDone)
    {
        Action.m_OnDone();
    }
}

/** @brief 0x14070B2B0 (read), and 0x140705DD0 for the player. */
static void StartScriptMode(ScriptCall& Call)
{
    if (auto* const pPerson = dynamic_cast<CActorHumanNpc*>(ScriptActors::GetInstance().FindUnique(Call.GetInt(0))))
    {
        pPerson->SetScriptMode(true);
        return;
    }

    Act(Call, { .m_Kind = ScriptAction::Kind::Stand });
}

/** @brief 0x1406E8BC0 (read). */
static void EndScriptMode(ScriptCall& Call)
{
    CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));

    if (auto* const pPlayer = dynamic_cast<ActorPlayable*>(pActor))
    {
        pPlayer->EndScriptMode();
    }
    else if (auto* const pPerson = dynamic_cast<CActorHumanNpc*>(pActor))
    {
        pPerson->SetScriptMode(false);
    }
    else if (auto* const pPartner = dynamic_cast<CActorPartner*>(pActor))
    {
        pPartner->DoForScript({});
    }
}

static ScriptAction MakeSeek(ScriptCall& Call)
{
    return { .m_Kind = ScriptAction::Kind::Seek,
             .m_bRuns = Call.GetInt(4) != 0,
             .m_Goal = { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) } };
}

/**
 * @brief 0x140704540 (read), and 0x1407048C0 (read), with which nobody is put to the goal who cannot get there: they are not here either.
 */
static void Seek(ScriptCall& Call)
{
    ScriptAction Action = MakeSeek(Call);
    Action.m_OnDone = GetFunction(Call, 5);
    Act(Call, std::move(Action));
}

/** @brief 0x140704BA0 (read). */
static void SeekWithSpeed(ScriptCall& Call)
{
    ScriptAction Action = MakeSeek(Call);
    Action.m_SpeedRate = Call.GetFloat(5);
    Action.m_OnDone = GetFunction(Call, 6);
    Act(Call, std::move(Action));
}

/** @brief To a place on the ground. 0x140703E50 (read). */
static void LookAtPlace(ScriptCall& Call)
{
    const CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));
    const CVector From = pActor != nullptr ? pActor->GetPosition() : CVector();
    const float Yaw = std::atan2(Call.GetFloat(1) - From.m_X, Call.GetFloat(2) - From.m_Z);

    Act(Call, { .m_Kind = ScriptAction::Kind::Look, .m_Yaw = Yaw, .m_OnDone = GetFunction(Call, 3) });
}

/** @brief To an angle in the world, in degrees. 0x140705F00 (read). */
static void TurnTo(ScriptCall& Call)
{
    Act(Call, { .m_Kind = ScriptAction::Kind::Look, .m_Yaw = Call.GetFloat(1) * kRadiansPerDegree, .m_OnDone = GetFunction(Call, 2) });
}

/** @brief 0x140705350, 0x140704F30 and 0x1407058E0 (read). The numbers say where an argument is, 0 where there is none. */
template <size_t StartFrame, size_t BlendFrames, size_t Function>
static void PlayMotion(ScriptCall& Call)
{
    const CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));

    if (dynamic_cast<const ActorPlayable*>(pActor) == nullptr && dynamic_cast<const CActorPartner*>(pActor) == nullptr)
    {
        ScriptActors::GetInstance().PlayMotion(Call.GetInt(0), Call.GetText(1), Call.GetInt(2), Call.GetText(Function));
        return;
    }

    ScriptAction Action = { .m_Kind = ScriptAction::Kind::PlayMotion, .m_Count = Call.GetInt(2), .m_Motion = Call.GetText(1) };
    Action.m_StartFrame = StartFrame != 0 ? Call.GetFloat(StartFrame) : Action.m_StartFrame;
    Action.m_BlendFrames = BlendFrames != 0 ? Call.GetFloat(BlendFrames) : Action.m_BlendFrames;
    Action.m_OnDone = GetFunction(Call, Function);
    Act(Call, std::move(Action));
}

/** @brief 0x1406FFF50, 0x1406FFEC0 and 0x1406FFF00 (read). */
static void SetNextSpeedMode(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetNextScriptSpeedMode(Call.GetInt(0));
    }
}

static void SetNextArrival(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetNextScriptArrival(static_cast<ScriptAction::Arrival>(Call.GetInt(0)));
    }
}

static void SetNextIgnored(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetNextScriptIgnored(Call.GetFloat(0));
    }
}

/** @brief A function for each: 0x1406CAEB0 to 0x1406CAF10, 0x1406CB980 to 0x1406CBF30, 0x1406CC2B0 to 0x1406CC3F0, 0x1406CC780 (read). */
template <uint32_t Action, bool IsForbidden>
static void Forbid(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetForbiddenByScript(Action, IsForbidden);
    }
}

/** @brief 0x1406EF9A0 and 0x1406EF9D0 (read): the wrong way round in retail, where scripts use only the first. */
template <bool IsStill>
static void SetStill(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetStaysInPlace(IsStill);
    }
}

/** @brief 0x1406FF6B0 (read). */
static void SetForcedToStay(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetForcedToStay(Call.GetInt(0) > 0);
    }
}

/** @brief 0x1406FFB90 (read). */
static void SetLimited(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetLimited(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406F8D40 (read). */
static void SetPathSpeed(ScriptCall& Call) { CPathCamera::GetInstance().SetSpeed(Call.GetFloat(0)); }

/** @brief How much walls count at first, and in how many seconds they count wholly. 0x1406FA8B0 (read). */
static void StartWallShare(ScriptCall& Call) { CSnowCamera::GetInstance().StartWallShare(Call.GetFloat(0), Call.GetFloat(1)); }

/** @brief 0x1406F1BA0 (read). */
static void ReserveDoorCamera(ScriptCall&) { CActorDoor::ReserveCamera(); }

/**
 * @brief _SetBattleCamera (0x1406F6CF0, read) is for CLookAtEnemyCamera, the older game's, which only comes when a script wants the
 * camera to look at something and has not said at what (0x1406E4D47, read); it is not built. What _SetEnableEnemyCameraEffect sets
 * (0x1406F8FD0, read) is read by nothing that a search found.
 */
static void DoNothing(ScriptCall&) {}

std::span<const ScriptCommand> GetCameraCommands(void) noexcept
{
    static constexpr ScriptCommand kCommands[] = {
        { "_SetEmtPathCameraPlaySpeed", &SetPathSpeed },
        { "_SetFreeCameraCollisionRate", &StartWallShare },
        { "_ReserveDoorCamera", &ReserveDoorCamera },
        { "_SetBattleCamera", &DoNothing },
        { "_SetEnableEnemyCameraEffect", &DoNothing },
        { "_BeginIntroductionCamera", &BeginIntroduction },
        { "_ChangeCamera", &ChangeCamera },
        { "_ChangeCameraStatus", &ChangeStatus },
        { "_ChangeCameraStatusWithLerpParam", &ChangeStatusWithOption },
        { "_ChangeCameraWithLerpParam", &ChangeCameraWithOption },
        { "_FitPreCamera", &GoOnFromCameraBefore },
        { "_ResetCameraStatusPath", &ResetPath },
        { "_ResetFreeCamera", &ResetFreeCamera },
        { "_ResetFreeCameraDirectionFixed", &ResetFreeCameraAlong },
        { "_ResetFreeCameraWithAngleOffset", &ResetFreeCameraWithAngles },
        { "_SetCameraLeverMode", &SetLeverMode },
        { "_SetCameraLeverTurnRangeRate", &SetLeverRange },
        { "_ClearCameraLeverTurnParams", &ClearLeverRange },
        { "_SetCameraStatusPathWithPosition", &SetPath },
        // 0x1403477C0 (read): this one leaves the angles of the free camera alone, as ours does.
        { "_SetCameraStatusPathWithPositionEx", &SetPath },
        { "_SetFixedCamera", &SetFixedCamera },
        { "_SetFixedCameraWithLookAt", &SetFixedCameraPastPlayer },
        { "_SetFixedCameraToActorWithLookAt", &SetFixedCameraPastPlayerToActor<false> },
        { "_SetFixedCameraToUniqueActorWithLookAt", &SetFixedCameraPastPlayerToActor<true> },
        { "_SetFixedCameraWithCurrentMat", &SetFixedCameraHere },
        { "_SetCameraCollision", &SetCollides },
    { "_BeginIntroductionCameraWithLerpParam", &BeginIntroductionWithOption },
    { "_StartPathCamera", &StartSharedWayAtPlayer },
    { "_StartPathCameraFromWorld", &StartSharedWay },
    { "_StopPointPathCamera", &StopPointWay },
    { "_SetFixedCameraLookPosLerp", &SetFixedCameraLag },
        { "_SetCameraCollisionDisableSec", &SetSecondsWithoutWalls },
        { "_SetFixedCameraToActor", &SetFixedCameraToActor<false> },
        { "_SetFixedCameraToPlayer", &SetFixedCameraToActor<true> },
        { "_SetFixedCameraToPlayerWithAxisRate", &SetFixedCameraToPlayerInPart },
        { "_SetFreeCameraDirection", &SetFreeCameraDirection },
        { "_SetFreeCameraDirectionWithLerpParam", &SetFreeCameraDirectionWithOption },

        { "_CancelPlayerDefaultStatusReserve", &CancelReservedStatus },
        { "_EndPlayerBaseActionSeek", &StopAutoWalk },
        { "_EndUniqueActorScriptMode", &EndScriptMode },
        { "_PlayerAttackDisable", &Forbid<snow::Forbidden_Attack, true> },
        { "_PlayerAttackEnable", &Forbid<snow::Forbidden_Attack, false> },
        { "_PlayerChargeDisable", &Forbid<snow::Forbidden_Charge, true> },
        { "_PlayerChargeEnable", &Forbid<snow::Forbidden_Charge, false> },
        { "_PlayerComboDisable", &Forbid<snow::Forbidden_Combo, true> },
        { "_PlayerComboEnable", &Forbid<snow::Forbidden_Combo, false> },
        { "_PlayerDashDisable", &Forbid<snow::Forbidden_Dodge, true> },
        { "_PlayerDashEnable", &Forbid<snow::Forbidden_Dodge, false> },
        { "_PlayerDoubleJumpDisable", &Forbid<snow::Forbidden_SecondJump, true> },
        { "_PlayerDoubleJumpEnable", &Forbid<snow::Forbidden_SecondJump, false> },
        { "_PlayerFlowAttackDisable", &Forbid<snow::Forbidden_AttackInAir, true> },
        { "_PlayerFlowAttackEnable", &Forbid<snow::Forbidden_AttackInAir, false> },
        { "_PlayerGuardDisable", &Forbid<snow::Forbidden_Guard, true> },
        { "_PlayerGuardEnable", &Forbid<snow::Forbidden_Guard, false> },
        { "_PlayerJumpDisable", &Forbid<snow::Forbidden_Jump, true> },
        { "_PlayerJumpEnable", &Forbid<snow::Forbidden_Jump, false> },
        { "_PlayerMagicDisable", &Forbid<snow::Forbidden_Magic, true> },
        { "_PlayerMagicEnable", &Forbid<snow::Forbidden_Magic, false> },
        { "_PlayerMoveDisable", &SetStill<false> },
        { "_PlayerMoveEnable", &SetStill<true> },
        { "_PlayerRunDisable", &Forbid<snow::Forbidden_Run, true> },
        { "_PlayerRunEnable", &Forbid<snow::Forbidden_Run, false> },
        { "_PlayerSetFixMoveLR", &SetGoesAlongPicture },
        { "_PlayerThrustDisable", &Forbid<snow::Forbidden_Heavy, true> },
        { "_PlayerThrustEnable", &Forbid<snow::Forbidden_Heavy, false> },
        { "_SetActionMode", &SetActionMode },
        { "_SetPlayerDefaultStatus", &ResetStatus },
        { "_SetPlayerDefaultStatusNoClearTarget", &ResetStatus }, // no target is built that it could leave
        { "_SetPlayerDefaultStatusReserve", &ReserveStatus<0> },
        { "_SetPlayerDefaultStatusReserveNoMove", &ReserveStatus<1> },
        { "_SetPlayerDefaultStatusReserveOption", &ReserveStatusWithOption },
        { "_SetPlayerForceNoMove", &SetForcedToStay },
        { "_SetPlayerLimitMode", &SetLimited },
        { "_SetPlayerNextScriptActionArriveMode", &SetNextArrival },
        { "_SetPlayerNextScriptActionIgnoreParam", &SetNextIgnored },
        { "_SetPlayerNextScriptActionSpeedMode", &SetNextSpeedMode },
        { "_SetUniqueActorScriptActionLook", &LookAtPlace },
        { "_SetUniqueActorScriptActionSeek", &Seek },
        { "_SetUniqueActorScriptActionSeekNoWarp", &Seek },
        { "_SetUniqueActorScriptActionSeekSetSpeed", &SeekWithSpeed },
        { "_SetUniqueActorScriptActionSetMotion", &PlayMotion<0, 0, 3> },
        { "_SetUniqueActorScriptActionSetMotion2", &PlayMotion<3, 0, 4> },
        { "_SetUniqueActorScriptActionSetMotionWithInter", &PlayMotion<3, 4, 5> },
        { "_SetUniqueActorScriptActionStay", &StartScriptMode },
        { "_SetUniqueActorScriptActionTurn", &TurnTo },
        { "_ShakeCamera", &ShakeByMotion },
        { "_ShakeCameraWithParamKey", &ShakeCameraByName },
        { "_ShakeSelfCameraSnow", &ShakeSelf },
        { "_SideViewModeOff", &SetSideView<false> },
        { "_SideViewModeOn", &SetSideView<true> },
        { "_StartPlayerBaseActionSeek", &StartAutoWalkTo },
        { "_StartPlayerBaseActionSeekDirection", &StartAutoWalk },
        { "_StartUniqueActorScriptMode", &StartScriptMode },
        { "_StopShakeCamera", &StopShake },
        { "_StopShakeCameraAll", &StopShakes },
        { "_WaitPlayerDefaultStatusReserve", &WaitForStatus },
    };

    return kCommands;
}
