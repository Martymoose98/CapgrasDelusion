#include "game/ScriptPathScenes.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CPointPathCamera.h"
#include "game/CSnowCamera.h"
#include "game/PartnerSwitch.h"
#include "game/PlayableManager.h"
#include "game/ScreenEffects.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/SnowEffectMan.h"
#include "game/StageEnvironmentManager.h"
#include "libtp/fnd/Text.h"
#include "libtp/math/VectorMath.h"
#include "libtp/res/ResFile.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::kTranslationColumn;

static constexpr float kFramesPerSecond = 60.0f;

ScriptPathScenes& ScriptPathScenes::GetInstance(void)
{
    static ScriptPathScenes s_Instance;

    return s_Instance;
}

// ---- The files --------------------------------------------------------------------------------------------------------------------------

void ScriptPathScenes::LoadFiles(std::string Level)
{
    static constexpr int32_t kNameLength = 256;

    std::transform(Level.begin(), Level.end(), Level.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
    m_Level = std::move(Level);

    for (auto& [Number, Which] : m_Files)
    {
        const tp::fnd::TextFormat<kNameLength> Name("snow/path/%s_path%03d_scrl", m_Level.c_str(), Number);
        Which.m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, Name.Get());
    }
}

bool ScriptPathScenes::IsLoading(void) const noexcept
{
    return std::ranges::any_of(m_Files, [](const auto& Asked) { return Asked.second.m_Pack && Asked.second.m_Pack->IsLoading(); });
}

void ScriptPathScenes::ReadFile(File& Which) const
{
    if (Which.m_bIsRead || !Which.m_Pack || !Which.m_Pack->IsReady())
    {
        return;
    }

    Which.m_bIsRead = true;

    for (const std::unique_ptr<tp::res::Resource>& Part : Which.m_Pack->GetResources())
    {
        if (const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(Part.get()))
        {
            Which.m_Ways = PathFile(pFile->GetHeader(), m_Level);
            break;
        }
    }
}

const PathFile::Way* ScriptPathScenes::FindWay(int32_t File, int32_t Way)
{
    const auto Found = m_Files.find(File);

    if (Found == m_Files.end())
    {
        return nullptr;
    }

    ReadFile(Found->second);
    const std::span<const PathFile::Way> Ways = Found->second.m_Ways.GetWays();

    return Way >= 0 && static_cast<size_t>(Way) < Ways.size() ? &Ways[static_cast<size_t>(Way)] : nullptr;
}

// ---- The beginning ----------------------------------------------------------------------------------------------------------------------

const PathPlayer& ScriptPathScenes::Walker::GetPlayer(void) const noexcept
{
    return IsCamera() ? CPointPathCamera::GetInstance().GetWay() : m_Player;
}

/** @brief Null for a number without a way; whoever goes there already is not brought again. */
ScriptPathScenes::Walker* ScriptPathScenes::AddWalker(Scene& To, const PathFile& Ways, int32_t Index)
{
    if (Index < 0 || static_cast<size_t>(Index) >= Ways.GetWays().size() || Ways.GetWays()[static_cast<size_t>(Index)].m_Keys.empty())
    {
        return nullptr;
    }

    const PathFile::Way* const pWay = &Ways.GetWays()[static_cast<size_t>(Index)];
    const auto Found = std::ranges::find_if(To.m_Walkers, [pWay](const auto& Other) { return Other->m_pWay == pWay; });

    if (Found != To.m_Walkers.end())
    {
        return Found->get();
    }

    Walker& Who = *To.m_Walkers.emplace_back(std::make_unique<Walker>());
    Who.m_pWay = pWay;
    Who.m_Speed = To.m_Speed;
    StartWalker(Who, To.m_Values);

    return &Who;
}

bool ScriptPathScenes::Start(StartValues Values)
{
    const auto Found = m_Files.find(Values.m_File);

    if (Found != m_Files.end())
    {
        ReadFile(Found->second);
    }

    const auto Index = static_cast<size_t>(Values.m_Scene);

    if (Found == m_Files.end() || Values.m_Scene < 0 || Index >= Found->second.m_Ways.GetScenes().size())
    {
        capgras::Log("the level has no scene %d in a file %d of ways", Values.m_Scene, Values.m_File);
        return false;
    }

    const PathFile& Ways = Found->second.m_Ways;
    const CpfScene& Source = Ways.GetScenes()[Index];

    Scene New;
    New.m_Values = std::move(Values);
    New.m_Speed = Source.m_Speed;

    for (const int32_t Way : Source.m_Ways)
    {
        AddWalker(New, Ways, Way);
    }

    // Whoever is looked at goes their way, too, even if the scene does not name it.
    for (const int32_t Way : Source.m_Ways)
    {
        Walker* const pWho = AddWalker(New, Ways, Way);
        const int32_t Target = pWho != nullptr ? pWho->m_pWay->m_Header.m_Target : CpfKey::kNothing;
        const Walker* const pTarget = Target != Way ? AddWalker(New, Ways, Target) : nullptr;

        if (pTarget == nullptr)
        {
            continue;
        }

        pWho->m_pTarget = pTarget;

        if (pWho->IsCamera())
        {
            const float(&Offset)[3] = pWho->m_pWay->m_Header.m_TargetOffset;
            CPointPathCamera::GetInstance().LookAt(&pTarget->GetPlayer(), { Offset[0], Offset[1], Offset[2] });
        }
    }

    capgras::Log("scene %d of the ways %d begins: %zu go, for %.2f s", New.m_Values.m_Scene, New.m_Values.m_File, New.m_Walkers.size(),
                 GetSecondsLeft(New));
    m_Scenes.push_back(std::move(New));

    return true;
}

/** @brief 0x14040E460 (read). */
void ScriptPathScenes::StartWalker(Walker& Who, const StartValues& Values)
{
    Who.m_bRuns = true;

    if (!Who.IsCamera())
    {
        Who.m_Player = PathPlayer(*Who.m_pWay, 1.0f, Values.m_bLoops);

        if (Who.m_pWay->m_Header.m_Kind == CpfWay::Kind::Actor)
        {
            BringActor(Who);
        }

        return;
    }

    CameraManager& Cameras = CameraManager::GetInstance();
    CPointPathCamera& Camera = CPointPathCamera::GetInstance();
    Camera.Start(*Who.m_pWay, Who.m_Speed, Values.m_bLoops);
    m_SceneSpeed = Who.m_Speed;

    if (Cameras.IsActive(Camera))
    {
        return;
    }

    Who.m_pCameraBefore = Cameras.GetActive();

    if (Who.m_pCameraBefore != nullptr)
    {
        Camera.SetDistance(Who.m_pCameraBefore->GetDistance());
    }

    Cameras.Remove(Camera);
    Cameras.Add(Camera);
    Cameras.SetActive(Camera, Values.m_BlendIn);
}

/** @brief 0x14040C5F0 (read). */
void ScriptPathScenes::BringActor(Walker& Who)
{
    static constexpr const char* kPlayer = "*player*";

    const int32_t Enemy = Who.m_pWay->m_Header.m_ActorNumber;
    const CMatrix& Place = Who.m_Player.GetMatrix();

    if (Who.m_pWay->m_Name == kPlayer)
    {
        snow::PartnerSwitch::GetInstance().Return();

        if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
        {
            pPlayer->EnterScene(true);
            Who.m_Actor = pPlayer->GetHandle();
        }

        return;
    }

    ScriptActors& Actors = ScriptActors::GetInstance();
    CActorModelBase* const pActor = Enemy >= 0 ? Actors.Put(ScriptActors::Kind::Enemy, Enemy, kEnemyId, Place)
                                               : Actors.Make(Who.m_pWay->m_Name, ActorMan::ClassNumber::Event, Place);

    if (pActor == nullptr)
    {
        capgras::Log("%s, who goes a way, is not there", Who.m_pWay->m_Name.c_str());
        return;
    }

    pActor->PlaceAt(Place, false);
    pActor->SetMovedByScene(true);
    Who.m_Actor = pActor->GetHandle();
}

// ---- Each frame -------------------------------------------------------------------------------------------------------------------------

void ScriptPathScenes::FollowCamera(void)
{
    static constexpr size_t kSpeed = CpfKey::Value_TimeSpeed;
    static constexpr size_t kFrames = CpfKey::Value_AreaFrames;

    CPointPathCamera& Camera = CPointPathCamera::GetInstance();
    const PathFile::Key* const pKey = CameraManager::GetInstance().IsActive(Camera) ? Camera.GetWay().GetKey() : nullptr;

    if (pKey == nullptr)
    {
        return;
    }

    const float (&Values)[CpfKey::Value_Count] = pKey->m_Data.m_Values;
    m_TimeSpeed = Values[kSpeed] > 0.0f ? Values[kSpeed] * m_SceneSpeed : m_SceneSpeed;
    Camera.SetWaySpeed(m_TimeSpeed);

    StageEnvironmentManager& Environment = StageEnvironmentManager::GetInstance();
    const int32_t Area = pKey->m_Data.m_Area;

    if (Area >= 0 && Environment.GetNumber() != static_cast<uint32_t>(Area))
    {
        Environment.ChangeTo(static_cast<uint32_t>(Area), Values[kFrames] / kFramesPerSecond / (m_TimeSpeed > 0.0f ? m_TimeSpeed : 1.0f));
    }
}

const char* ScriptPathScenes::GetPlayersAction(void) const noexcept
{
    if (m_Level == "c_tokyo_field_01")
    {
        return "kt_path_event_tokyo";
    }

    return m_Level == "b_castle_field_02" ? "kt_path_event_castle" : nullptr;
}

void ScriptPathScenes::BeginMotion(const Walker& Who, CActorModelBase& Actor, const PathFile::Key& Key) const
{
    const float (&Values)[CpfKey::Value_Count] = Key.m_Data.m_Values;
    const auto Named = Who.m_pWay->m_Motions.find(Key.m_Data.m_Motion);

    if (Key.m_Data.m_Motion < 0)
    {
        return;
    }

    auto* const pPlayer = dynamic_cast<snow::ActorPlayable*>(&Actor);
    const char* const pAction = pPlayer != nullptr ? GetPlayersAction() : nullptr;

    if (pPlayer != nullptr)
    {
        pPlayer->SetShown(true);
    }

    if (pAction != nullptr)
    {
        if (!pPlayer->IsActionPlaying() && !pPlayer->PlayAction(pAction))
        {
            capgras::Log("the player has no action %s", pAction);
        }

        return;
    }

    const std::string& Name = Named != Who.m_pWay->m_Motions.end() ? Named->second : std::string();
    const size_t Mark = Name.find('_');
    int32_t Motion = Actor.GetMotion().IsCreated() ? Actor.GetMotion().Find(Name) : tp::mot::MotionPackages::kNoMotion;

    // As everywhere, by what stands behind the model if the whole name is not there (inferred for these files).
    if (Motion == tp::mot::MotionPackages::kNoMotion && Actor.GetMotion().IsCreated() && Mark != std::string::npos)
    {
        Motion = Actor.GetMotion().Find(std::string_view(Name).substr(Mark));
    }

    if (Motion == tp::mot::MotionPackages::kNoMotion)
    {
        capgras::Log("%s, who goes a way, has no motion %s", Actor.GetModelName().c_str(), Name.c_str());
        return;
    }

    Actor.Play(0, { .m_Motion = Motion,
                    .m_BlendTime = Values[CpfKey::Value_MotionBlend],
                    .m_bLoops = Key.m_Data.m_bLoops != 0,
                    .m_Start = tp::mot::MotionOrder::Start::GoOn,
                    .m_Speed = Values[CpfKey::Value_MotionSpeed],
                    .m_Frame = Values[CpfKey::Value_MotionStart] });
}

/** @brief The part of 0x14040CB20 (read) that has to do with somebody. */
void ScriptPathScenes::MoveActor(Walker& Who, CActorModelBase& Actor, float Seconds) const
{
    auto* const pPlayer = dynamic_cast<snow::ActorPlayable*>(&Actor);
    const PathFile::Key* const pKey = Who.m_Player.GetKey();

    if (Who.m_Player.IsAtNewKey() && pKey != nullptr)
    {
        BeginMotion(Who, Actor, *pKey);
    }

    // An action that takes the player along itself is not disturbed.
    if (pPlayer == nullptr || !pPlayer->IsActionPlaying() || pPlayer->GetRootWayRate() == 0.0f)
    {
        Actor.PlaceAt(Who.m_Player.GetMatrix(), false);
    }

    if (pPlayer != nullptr)
    {
        const bool Looks = Who.m_pTarget != nullptr && !Who.m_pTarget->GetPlayer().IsOver();
        const float(&Offset)[3] = Who.m_pWay->m_Header.m_TargetOffset;

        if (Looks)
        {
            const CVector Target = Who.m_pTarget->GetPlayer().GetMatrix().GetColumn(kTranslationColumn);
            pPlayer->GetNeck()->SetForcedPoint(Target + CVector{ Offset[0], Offset[1], Offset[2] });
        }

        // What it does itself goes on with the others: PlayableManager::Update.
        return;
    }

    Actor.AdvanceInScene(Seconds);
}

void ScriptPathScenes::UpdateEffects(Walker& Who, const PathFile::Key* pNew, const CMatrix& Place)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    for (size_t Index = 0; Index < CpfKey::kEffects; ++Index)
    {
        tp::effect_lib::CEffectHandle& Effect = Who.m_Effects[Index];
        const int32_t Wanted = pNew != nullptr ? pNew->m_Data.m_Effects[Index] : CpfKey::kNothing;
        const bool IsSame = Effects.IsPlaying(Effect) && Who.m_EffectNumbers[Index] == Wanted;

        if (Wanted == CpfKey::kStops || (Wanted >= 0 && !IsSame))
        {
            Effects.Stop(Effect, false);
        }

        if (Wanted >= 0 && !IsSame)
        {
            const float Size = pNew->m_Data.m_Values[CpfKey::Value_EffectSize];
            Effect = Effects.CreateByNumber(static_cast<uint32_t>(Wanted), Place);
            Who.m_EffectNumbers[Index] = Wanted;

            if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Effect))
            {
                pEffect->SetScale({ Size, Size, Size, Size });
            }
        }

        if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Effect))
        {
            pEffect->SetSpeed(Who.m_Speed);
            pEffect->SetTransform(Place);
        }
    }
}

void ScriptPathScenes::UpdateSound(Walker& Who, const PathFile::Key* pNew, const CVector& Place)
{
    static constexpr float kFadeSeconds = 0.0f;

    CAudioMan& Audio = CAudioMan::GetInstance();
    const int32_t Wanted = pNew != nullptr ? pNew->m_Data.m_Sound : CpfKey::kNothing;
    const bool IsSame = Audio.IsPlaying(Who.m_Sound) && Who.m_SoundNumber == Wanted;

    if (Wanted == CpfKey::kStops || (Wanted >= 0 && !IsSame))
    {
        Audio.Stop(Who.m_Sound, kFadeSeconds);
    }

    if (Wanted >= 0 && !IsSame)
    {
        Who.m_Sound = Audio.PlaySe(static_cast<uint32_t>(Wanted), &Place, pNew->m_Data.m_Values[CpfKey::Value_Volume]);
        Who.m_SoundNumber = Wanted;
    }

    if (Audio.IsPlaying(Who.m_Sound))
    {
        Audio.SetPosition(Who.m_Sound, Place);
    }
}

void ScriptPathScenes::ChangePicture(const PathFile::Key& Key)
{
    const float Seconds = Key.m_Data.m_Values[CpfKey::Value_PictureSeconds];

    if (Key.m_Data.m_Values[CpfKey::Value_CameraShake] > 0.0f)
    {
        capgras::NotBuilt(0x1403466D0, "the motions of the camera that the program holds itself (scenes along a path)");
    }

    switch (Key.m_Data.m_Picture)
    {
    case CpfKey::Picture::Stays:
        break;

    case CpfKey::Picture::BlursByFirstKind:
    case CpfKey::Picture::BlursBySecondKind:
    {
        // 0x1403598E0 takes pixels, and the callers say the middle; the two kinds differ in a byte that nobody reads.
        static constexpr float kMiddle = 0.5f;
        const float Length = Key.m_Data.m_Values[CpfKey::Value_BlurPower] * snow::ScreenEffects::kLengthScale;
        snow::ScreenEffects::GetInstance().SetRadialBlurOnScreen(kMiddle, kMiddle, { Length, 1.0f, 1.0f }, Seconds);
        break;
    }

    case CpfKey::Picture::TurnsBlack:
        ScreenFade::GetSceneInstance().HidePicture(ScreenFade::Colour::Black, Seconds);
        break;

    case CpfKey::Picture::TurnsWhite:
        ScreenFade::GetSceneInstance().HidePicture(ScreenFade::Colour::White, Seconds);
        break;
    }
}

/** @brief 0x14040CB20 (read): it stands where the way was before this step. */
void ScriptPathScenes::UpdateWalker(Walker& Who, float Seconds) const
{
    if (!Who.m_bRuns)
    {
        return;
    }

    if (Who.IsCamera())
    {
        const CPointPathCamera& Camera = CPointPathCamera::GetInstance();
        Who.m_bRuns = CameraManager::GetInstance().IsActive(Camera) && !Camera.IsOver();

        return;
    }

    const CMatrix Place = Who.m_Player.GetMatrix();
    const CVector Point = Place.GetColumn(kTranslationColumn);
    const PathFile::Key* const pNew = Who.m_Player.IsAtNewKey() ? Who.m_Player.GetKey() : nullptr;

    if (Who.m_pWay->m_Header.m_LookPriority > 0)
    {
        if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
        {
            pPlayer->GetNeck()->SetForcedPoint(Point);
        }
    }

    if (auto* const pActor = dynamic_cast<CActorModelBase*>(CActor::Find(Who.m_Actor)))
    {
        MoveActor(Who, *pActor, Seconds * Who.m_Speed);
    }

    UpdateEffects(Who, pNew, Place);
    UpdateSound(Who, pNew, Point);

    if (pNew != nullptr)
    {
        ChangePicture(*pNew);
    }

    if (Who.m_Player.IsOver())
    {
        Who.m_bRuns = false;
        return;
    }

    Who.m_Player.Advance(Seconds * Who.m_Speed);
}

/** @brief By the camera, or else by whoever is longest on their way. 0x14040D860 and 0x14040D900 (read). */
float ScriptPathScenes::GetSecondsLeft(const Scene& Which) noexcept
{
    float Longest = 0.0f;

    for (const std::unique_ptr<Walker>& Who : Which.m_Walkers)
    {
        if (Who->IsCamera())
        {
            return Who->GetPlayer().GetSecondsLeft();
        }

        Longest = std::max(Longest, Who->m_Player.GetSecondsLeft());
    }

    return Longest;
}

void ScriptPathScenes::Update(float Seconds)
{
    static constexpr float kLeastWayBack = 0.01f;

    FollowCamera();

    // What is called may begin another scene.
    std::vector<std::function<void(void)>> Done;

    for (Scene& Current : m_Scenes)
    {
        for (const std::unique_ptr<Walker>& Who : Current.m_Walkers)
        {
            UpdateWalker(*Who, Seconds);
        }

        const bool IsOver = std::ranges::none_of(Current.m_Walkers, [](const auto& Who) { return Who->m_bRuns; });
        const float Early = Current.m_Values.m_SecondsBeforeEnd;

        if (IsOver)
        {
            for (const std::unique_ptr<Walker>& Who : Current.m_Walkers)
            {
                Stop(*Who, Current.m_Values.m_BlendOut, false);
            }

            CSnowCamera& Usual = CSnowCamera::GetInstance();
            const CCamera* const pBefore = std::as_const(CameraManager::GetInstance()).GetBefore();

            if (Current.m_Values.m_BlendOut > kLeastWayBack && pBefore != nullptr && pBefore != &Usual)
            {
                Usual.GoOnFrom(*pBefore);
            }

            Current.m_Walkers.clear();
            capgras::Log("scene %d of the ways %d is over", Current.m_Values.m_Scene, Current.m_Values.m_File);
        }

        if ((IsOver || (Early > 0.0f && GetSecondsLeft(Current) <= Early)) && Current.m_Values.m_OnDone)
        {
            Done.push_back(std::exchange(Current.m_Values.m_OnDone, {}));
        }
    }

    std::erase_if(m_Scenes, [](const Scene& Which) { return Which.m_Walkers.empty(); });

    for (const std::function<void(void)>& Call : Done)
    {
        Call();
    }
}

// ---- The end ----------------------------------------------------------------------------------------------------------------------------

void ScriptPathScenes::Stop(Walker& Who, float Seconds, bool AtOnce)
{
    static constexpr float kSoundFade = 0.0f;

    m_TimeSpeed = 1.0f;

    if (Who.IsCamera())
    {
        if (Who.m_pCameraBefore != nullptr)
        {
            CameraManager::GetInstance().SetActive(*Who.m_pCameraBefore, Seconds);
        }

        CPointPathCamera::GetInstance().Stop();
    }

    if (auto* const pPlayer = dynamic_cast<snow::ActorPlayable*>(CActor::Find(Who.m_Actor)))
    {
        pPlayer->LeaveScene();
        pPlayer->GetNeck()->SetForcedPoint(std::nullopt);
        pPlayer->SetShown(true);
    }
    else if (CActor* const pActor = CActor::Find(Who.m_Actor))
    {
        // Whom the script knows by a number stays, and has a life of their own from now on.
        if (Who.m_pWay->m_Header.m_ActorNumber < 0 || AtOnce)
        {
            ActorMan::GetInstance().Remove(*pActor);
        }
        else
        {
            pActor->SetMovedByScene(false);
            pActor->SetShown(true);
            const CVector Place = pActor->GetPosition();
            capgras::Log("enemy %d stays at (%.2f %.2f %.2f)", Who.m_pWay->m_Header.m_ActorNumber, Place.m_X, Place.m_Y, Place.m_Z);
        }
    }

    Who.m_Actor = {};

    // Those that do not end by themselves have to be stopped, the others play on.
    for (const tp::effect_lib::CEffectHandle Effect : Who.m_Effects)
    {
        const tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Effect);

        if (pEffect != nullptr && (AtOnce || pEffect->IsLooping()))
        {
            SnowEffectMan::GetInstance().Stop(Effect, true);
        }
    }

    if (AtOnce)
    {
        CAudioMan::GetInstance().Stop(Who.m_Sound, kSoundFade);
    }
}

void ScriptPathScenes::StopAll(void)
{
    for (Scene& Current : m_Scenes)
    {
        for (const std::unique_ptr<Walker>& Who : Current.m_Walkers)
        {
            Stop(*Who, 0.0f, true);
        }
    }

    m_Scenes.clear();
}

void ScriptPathScenes::Clear(void)
{
    StopAll();
    m_Files.clear();
}
