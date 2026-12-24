#include "LevelViewTask.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>

#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorMan.h"
#include "game/AppDecalManager.h"
#include "game/BgManager.h"
#include "game/CActorHansel.h"
#include "game/CActorHasScript.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorPartner.h"
#include "game/CActorVehicle.h"
#include "game/CAudioMan.h"
#include "game/CCaptionText.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/CTalkWindow.h"
#include "game/CollisionWorld.h"
#include "game/CPlayerParam.h"
#include "game/CompanionMan.h"
#include "game/DamageMan.h"
#include "game/Destinations.h"
#include "game/DropItems.h"
#include "game/EnvironmentAreas.h"
#include "game/GameProgress.h"
#include "game/GameWindows.h"
#include "game/InputManager.h"
#include "game/LoadingScreen.h"
#include "game/MapInfoWindow.h"
#include "game/PhysicsBoneManager.h"
#include "game/PartnerSwitch.h"
#include "game/PlayableManager.h"
#include "game/RadioWindow.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptEventItem.h"
#include "game/ScriptSounds.h"
#include "game/SnowEffectMan.h"
#include "game/WeaponMan.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gi/GiManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxRenderSystem;
using tp::hid::KeyCode;
using tp::rhi::RefPtr;

static constexpr uint32_t kListMemorySize = 0x800000;
static constexpr uint32_t kFullScreenVertices = 3;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr float kFieldOfView = 50.0f * kRadiansPerDegree; // of our own camera, from top to bottom

/** @brief Shows a target of the G-buffer. Ours: nothing lights it yet. Which value is where is read in the game's shaders. */
static constexpr char kShaderSource[] = R"hlsl(
Texture2D<float4> texGBuffer0 : register(t0); // base colour; in w the kind of the surface
Texture2D<float4> texGBuffer1 : register(t1); // occlusion, roughness and metal, in the material's order
Texture2D<float4> texGBuffer2 : register(t2); // light that does not come from lamps
Texture2D<float4> texGBuffer3 : register(t3); // normal, halved and moved to between 0 and 1
Texture2D<float4> texGBuffer4 : register(t4);
Texture2D<float> texDepth : register(t5);
Texture2D<float4> texLight : register(t6); // of the lamps and the sun

float4 ScreenVs(uint Id : SV_VertexID) : SV_Position { return float4(Id == 1 ? 3 : -1, Id == 2 ? 3 : -1, 0, 1); }

float3 Encode(float3 Colour) { return pow(saturate(Colour), 1 / 2.2); }

// A lamp over the shoulder and a little light from the sky, so that shapes can be told apart.
float4 LampPs(float4 Position : SV_Position) : SV_Target
{
    const int3 Pixel = int3(Position.xy, 0);
    const float3 Normal = normalize(texGBuffer3.Load(Pixel).xyz * 2 - 1 + 1e-5);
    const float Light = 0.35 + 0.65 * saturate(dot(Normal, normalize(float3(0.4, 0.8, 0.45)))) + 0.15 * saturate(-Normal.x);
    return float4(texDepth.Load(Pixel) == 1 ? float3(0.02, 0.03, 0.05) : Encode(texGBuffer0.Load(Pixel).rgb * Light * 1.6), 1);
}
float4 BaseColourPs(float4 Position : SV_Position) : SV_Target { return float4(Encode(texGBuffer0.Load(int3(Position.xy, 0)).rgb), 1); }
float4 SurfacePs(float4 Position : SV_Position) : SV_Target { return float4(texGBuffer1.Load(int3(Position.xy, 0)).rgb, 1); }
float4 LightPs(float4 Position : SV_Position) : SV_Target { return float4(Encode(texGBuffer2.Load(int3(Position.xy, 0)).rgb), 1); }
float4 NormalPs(float4 Position : SV_Position) : SV_Target { return float4(texGBuffer3.Load(int3(Position.xy, 0)).rgb, 1); }
float4 OtherPs(float4 Position : SV_Position) : SV_Target { return float4(texGBuffer4.Load(int3(Position.xy, 0)).rgb, 1); }
float4 LitPs(float4 Position : SV_Position) : SV_Target { return float4(Encode(texLight.Load(int3(Position.xy, 0)).rgb), 1); }
float4 DepthPs(float4 Position : SV_Position) : SV_Target { return pow(texDepth.Load(int3(Position.xy, 0)), 200).xxxx; }

cbuffer cbFade : register(b0) { float4 FadeColour; };
float4 FadePs(float4 Position : SV_Position) : SV_Target { return FadeColour; }
)hlsl";

LevelViewTask::LevelViewTask(std::string MapName, std::optional<ViewPoint> Start, uint32_t Shown, std::optional<float> Ev,
                             std::optional<StageId> Stage, ModelChoice Model)
    : m_MapName(std::move(MapName)), m_Start(Start), m_Shown(std::min(Shown, kFinishedPicture)), m_Ev(Ev), m_Stage(Stage),
      m_ModelChoice(std::move(Model)), m_Way(m_ModelChoice.m_Way)
{}

static RefPtr<tp::rhi::Shader> Compile(tp::rhi::Device& Device, tp::rhi::StageMask Stage, const char* Entry)
{
    const char* const Target = Stage == tp::rhi::StageMask_Vertex ? "vs_5_0" : "ps_5_0";
    Microsoft::WRL::ComPtr<ID3DBlob> Bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;

    if (FAILED(D3DCompile(kShaderSource, sizeof(kShaderSource) - 1, "level_view", nullptr, nullptr, Entry, Target,
                          D3DCOMPILE_ENABLE_STRICTNESS, 0, &Bytecode, &Errors)))
    {
        capgras::Log("%s: %s", Entry, Errors != nullptr ? static_cast<const char*>(Errors->GetBufferPointer()) : "no compiler");
        return {};
    }

    return Device.CreateShader(Stage, { static_cast<const uint8_t*>(Bytecode->GetBufferPointer()), Bytecode->GetBufferSize() });
}

bool LevelViewTask::Prepare(void)
{
    static constexpr const char* kEntries[kPictureCount] = { "LampPs",   "BaseColourPs", "SurfacePs", "LightPs",
                                                             "NormalPs", "OtherPs",      "DepthPs",   "LitPs" };

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    tp::rhi::PipelineDesc Desc;
    Desc.m_VertexShader = Compile(Device, tp::rhi::StageMask_Vertex, "ScreenVs");

    for (uint32_t Index = 0; Index < kPictureCount; ++Index)
    {
        Desc.m_PixelShader = Compile(Device, tp::rhi::StageMask_Pixel, kEntries[Index]);
        m_Pictures[Index] = Desc.m_PixelShader ? Device.CreatePipelineState(Desc) : RefPtr<tp::rhi::PipelineState>();

        if (!m_Pictures[Index])
        {
            return false;
        }
    }

    Desc.m_PixelShader = Compile(Device, tp::rhi::StageMask_Pixel, "FadePs");
    Desc.m_Blend = tp::rhi::BlendMode::Alpha;
    m_FadePicture = Desc.m_PixelShader ? Device.CreatePipelineState(Desc) : RefPtr<tp::rhi::PipelineState>();

    if (!m_FadePicture || !m_FadeColour.Initialize(Device) || !m_SceneFadeColour.Initialize(Device))
    {
        return false;
    }

    for (RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    // A model alone can be put into the light of a stage too. Without one it is shown as it is, without a curve.
    StageEnvironmentManager::GetInstance().LoadFiles();
    snow::app_physics_bone_manager::GetInstance().LoadFiles();
    m_Renderer.GetPfxSettings().m_DisplayMap.m_Kind = tp::gx::DisplayMapKind::None;

    return tp::gi::GiManager::GetInstance().Initialize(Device) && m_Renderer.Initialize(Device);
}

/** @brief The highest floor at the model's place: under a roof or a bridge the height has to be given. */
void LevelViewTask::PutModelOnFloor(void)
{
    const tp::K_MATH::BoundingBox& Whole = m_Background.GetBox();
    tp::K_MATH::CVector& Place = m_ModelChoice.m_Place.m_Position;
    Place.m_Y = Whole.m_Max.m_Y;

    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, 0.0f, Whole.m_Max.m_Y - Whole.m_Min.m_Y);
    Place.m_Y = Floor.m_bHit ? Floor.m_Point.m_Y : 0.0f;
    capgras::Log(Floor.m_bHit ? "the floor at (%.1f %.1f) is at %.2f" : "no floor at (%.1f %.1f), so the model stands at %.2f", Place.m_X,
                 Place.m_Z, Place.m_Y);
}

static tp::K_MATH::CMatrix MakePlace(const ViewPoint& Point) noexcept
{
    tp::K_MATH::CMatrix Place =
        tp::K_MATH::MakeRotationY(Point.m_Yaw * kRadiansPerDegree) * tp::K_MATH::MakeRotationX(Point.m_Pitch * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Point.m_Position);

    return Place;
}

void LevelViewTask::KeepEffect(void)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if (!m_ModelChoice.m_EffectPack.empty())
    {
        Effects.LoadPack(m_ModelChoice.m_EffectPack.c_str()); // a new map lets go of it
    }

    if (Effects.IsLoading() || Effects.IsPlaying(m_ChosenEffect))
    {
        return;
    }

    static constexpr int kDecimal = 10;
    const std::string Name = m_ModelChoice.m_Effect;
    const tp::K_MATH::CMatrix Place = MakePlace(m_ModelChoice.m_Place);

    if (static constexpr std::string_view kDecal = "decal"; Name.starts_with(kDecal))
    {
        AppDecalManager& Decals = AppDecalManager::GetInstance();
        const auto Kind = static_cast<int32_t>(strtol(Name.c_str() + kDecal.size(), nullptr, kDecimal));
        m_ChosenDecal = Decals.Has(m_ChosenDecal) ? m_ChosenDecal : Decals.Create(Kind, Place);

        return;
    }

    const bool bIsNumber = Name.find_first_not_of("0123456789") == std::string::npos;
    m_ChosenEffect = bIsNumber ? Effects.CreateByNumber(static_cast<uint32_t>(strtoul(Name.c_str(), nullptr, kDecimal)), Place)
                               : Effects.Create(Name.c_str(), Place);

    if (!Effects.IsPlaying(m_ChosenEffect))
    {
        capgras::Log("there is no effect %s", Name.c_str());
        m_ModelChoice.m_Effect.clear();
    }
    else if (!m_bHasShownEffect)
    {
        m_bHasShownEffect = true;
        capgras::Log("effect %s begins after %.1f seconds", Name.c_str(), m_Seconds);
    }
}

bool LevelViewTask::PlayMotion(int32_t Motion)
{
    static constexpr int32_t kShortest = 2;
    static constexpr float kBlendSeconds = 0.25f;

    CActorModelBase& Actor = *GetModel();
    const tp::mot::MotionPackages& Motions = Actor.GetMotion().GetMotions();
    const int32_t Count = Motions.GetCount();

    for (int32_t Step = 0; Step < Count; ++Step)
    {
        const int32_t Wanted = (Motion + Step) % Count;
        const tp::mot::Cmf Data = Motions.Get(Wanted);

        if (!Data.IsValid() || Data.GetFrameCount() < kShortest)
        {
            continue;
        }

        tp::mot::MotionOrder Order;
        Order.m_Motion = Wanted;
        Order.m_BlendTime = m_Motion < 0 ? 0.0f : kBlendSeconds;

        // A pose is held: its end is not quite its beginning, and a dead dog would twitch.
        Order.m_bLoops = Motions.GetName(Wanted).find("^pose") == std::string::npos;

        m_Motion = Wanted;
        capgras::Log("motion %d: %s, %d frames", Wanted, Data.GetName(), static_cast<int32_t>(Data.GetFrameCount()));

        return Actor.Play(0, Order);
    }

    return false;
}

void LevelViewTask::CreateModel(void)
{
    static constexpr tp::K_MATH::CVector kBefore = { 0.0f, 1.0f, 2.8f }; // from a character's feet to a camera that sees all of it
    static constexpr int kDecimal = 10;

    if (m_ModelChoice.m_PackName.empty())
    {
        return;
    }

    auto* const pActor =
        static_cast<CActorModelBase*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::Event, MakePlace(m_ModelChoice.m_Place)));

    if (!pActor->SetModel(m_ModelPack))
    {
        capgras::Log("%s has no model", m_ModelChoice.m_PackName.c_str());
        ActorMan::GetInstance().Remove(*pActor);
        return;
    }

    m_Model = pActor->GetHandle();
    capgras::Log("%s: %s skeleton, %d motions, %s", m_ModelChoice.m_PackName.c_str(),
                 pActor->GetMotion().IsNew() ? "libtp's" : "the older engine's", pActor->GetMotion().GetMotions().GetCount(),
                 pActor->GetMesh() != nullptr ? "a mesh" : "no mesh that can be drawn");

    const std::string& Motion = m_ModelChoice.m_Motion;
    char* End = nullptr;
    const long Number = strtol(Motion.c_str(), &End, kDecimal);
    const bool IsNumber = End != Motion.c_str() && *End == '\0';
    const int32_t Wanted = IsNumber ? static_cast<int32_t>(Number) : pActor->GetMotion().GetMotions().Find(Motion.c_str());

    if (!PlayMotion(Motion.empty() || Wanted == tp::mot::MotionPackages::kNoMotion ? 0 : Wanted) ||
        (!Motion.empty() && Wanted == tp::mot::MotionPackages::kNoMotion))
    {
        capgras::Log("no motion %s", Motion.c_str());
    }

    m_View = m_Start.value_or(ViewPoint{ m_ModelChoice.m_Place.m_Position + kBefore });
    m_bFramesModel = !m_Start;
}

void LevelViewTask::FrameModel(void) noexcept
{
    static constexpr float kPitch = -12.0f; // degrees, a little from above

    const CActorModelBase* const pModel = GetModel();

    if (pModel == nullptr || pModel->GetMesh() == nullptr || pModel->GetMesh()->GetWorldBox().IsEmpty())
    {
        return;
    }

    const tp::K_MATH::BoundingBox& Box = pModel->GetMesh()->GetWorldBox();
    const tp::K_MATH::CVector Middle = (Box.m_Min + Box.m_Max) * 0.5f;
    const float Radius = tp::K_MATH::GetLength(Box.m_Max - Box.m_Min) * 0.5f;
    const float Distance = Radius / sinf(kFieldOfView * 0.5f);

    m_View = { Middle, 0.0f, kPitch };
    m_View.m_Position = Middle + MakePlace(m_View).GetColumn(2) * Distance;
    m_bFramesModel = false;
}

bool LevelViewTask::IsPlaying(void) const noexcept
{
    return !m_Start && snow::PlayableManager::GetInstance().GetPlayer() != nullptr;
}

/** @brief What animals do by their programs, and where. */
static void LogAnimals(float Seconds)
{
    const tp::K_MATH::CVector Player = snow::PlayableManager::GetInstance().GetPlayer()->GetPosition();

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        const auto* const pAnimal = dynamic_cast<const CActorHasScript*>(Actor.get());

        if (pAnimal == nullptr)
        {
            continue;
        }

        const tp::K_MATH::CVector Place = pAnimal->GetPosition();
        const actor_state::State& State = pAnimal->GetState();
        const int32_t Life = pAnimal->GetParameters() != nullptr ? pAnimal->GetParameters()->GetLife() : 0;
        capgras::Log("%.2f s: %s %u at (%.2f %.2f %.2f), looks %.0f, %.2f m/s, %s, movement %d with motion %d, life %d, %.2f m away",
                     Seconds, pAnimal->GetModelName().c_str(), pAnimal->GetNumber(), Place.m_X, Place.m_Y, Place.m_Z,
                     CCamera::GetYawOf(pAnimal->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn)) / kRadiansPerDegree,
                     tp::K_MATH::GetLength(pAnimal->GetVelocity()), std::string(pAnimal->GetProgramState()).c_str(),
                     static_cast<int32_t>(State.m_Kind), State.m_Motion, Life, tp::K_MATH::GetLength(Place - Player));
    }
}

void LevelViewTask::LogDeeds(void) noexcept
{
    const snow::ActorPlayable& Player = *snow::PlayableManager::GetInstance().GetPlayer();
    const char* const pName = Player.GetCommands().GetListName();
    const size_t HitCount = DamageMan::GetInstance().GetHits().size();

    if (pName != m_pDeed)
    {
        capgras::Log("%.2f s: the player does %s", m_PlayedSeconds, pName != nullptr ? pName : "nothing");
        m_pDeed = pName;
    }

    std::string Lives;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        const auto* const pEnemy = dynamic_cast<const CActorVehicle*>(Actor.get());

        if (pEnemy != nullptr && pEnemy->GetParameters() != nullptr)
        {
            Lives += " " + std::to_string(pEnemy->GetParameters()->GetLife());
        }

        const auto* const pPartner = dynamic_cast<const CActorPartner*>(Actor.get());

        if (pPartner != nullptr && pPartner->GetParameters() != nullptr)
        {
            Lives += " a companion " + std::to_string(pPartner->GetParameters()->GetLife()) + " in state " +
                     std::to_string(static_cast<int32_t>(pPartner->GetState()));
        }
    }

    if (Lives != m_Lives)
    {
        capgras::Log("%.2f s: life of the enemies:%s", m_PlayedSeconds, Lives.empty() ? " none is left" : Lives.c_str());
        m_Lives = Lives;
    }

    // What a boss does shows nowhere else.
    std::string Bosses;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if (const auto* const pBoss = dynamic_cast<const CActorHansel*>(Actor.get()))
        {
            const auto Playing = pBoss->GetPlayingNumber();

            Bosses += " " + std::to_string(pBoss->GetClassNumber()) + ": motion " +
                      (Playing ? std::to_string(static_cast<int32_t>(*Playing)) : "-") + (pBoss->HasGuardUp() ? ", guard" : "") +
                      (pBoss->IsAlive() ? "" : ", dead") + ";";
        }
    }

    if (Bosses != m_Bosses)
    {
        capgras::Log("%.2f s: the bosses do%s", m_PlayedSeconds, Bosses.c_str());
        m_Bosses = Bosses;
    }

    static constexpr float kPlacesInterval = 2.0f; // seconds

    // How everybody comes nearer, for those that --enemies has put there.
    if (m_bLogsEnemies && m_PlayedSeconds >= m_NextPlaces)
    {
        m_NextPlaces = m_PlayedSeconds + kPlacesInterval;
        std::string Places;

        for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
        {
            const auto* const pEnemy = dynamic_cast<const CActorVehicle*>(Actor.get());

            if (pEnemy != nullptr && pEnemy->GetParameters() != nullptr)
            {
                char Text[32] = {};
                snprintf(Text, sizeof(Text), " %.1f", tp::K_MATH::GetLength(pEnemy->GetPosition() - Player.GetPosition()));
                Places += Text;
            }
        }

        capgras::Log("%.2f s: metres to the enemies:%s", m_PlayedSeconds, Places.c_str());
        LogAnimals(m_PlayedSeconds);
    }

    const int32_t Life = Player.GetParameters() != nullptr ? Player.GetParameters()->GetLife() : 0;

    if (Life != m_PlayerLife)
    {
        capgras::Log("%.2f s: life of the player: %d", m_PlayedSeconds, Life);
        m_PlayerLife = Life;
    }

    const auto* const pNumbers = dynamic_cast<const CPlayerParam*>(Player.GetParameters());

    if (const int32_t Magic = pNumbers != nullptr ? static_cast<int32_t>(pNumbers->GetMagic()) : 0; Magic != m_PlayerMagic)
    {
        capgras::Log("%.2f s: magic power of the player: %d", m_PlayedSeconds, Magic);
        m_PlayerMagic = Magic;
    }

    const int32_t Guard = Player.GetParameters() != nullptr ? Player.GetParameters()->GetGuard() : 0;

    if (Guard < m_PlayerGuard)
    {
        capgras::Log("%.2f s: guard of the player: %d of %d", m_PlayedSeconds, Guard, Player.GetParameters()->GetMaxGuard());
    }

    m_PlayerGuard = Guard;

    if (HitCount != m_HitCount)
    {
        capgras::Log("%.2f s: %zu hits in the world", m_PlayedSeconds, HitCount);
        m_HitCount = HitCount;
    }
}

/** @brief Whoever is next to the player and in the way: whether one makes room for the other shows in two of these lines. */
static void LogNearestActor(const tp::K_MATH::CVector& Place, const CActor* pExcept = nullptr)
{
    const CActor* pNearest = nullptr;
    float Nearest = 0.0f;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        const float Distance = tp::K_MATH::GetLength(Actor->GetPosition() - Place);

        if (Actor.get() != pExcept && Actor->IsSolid() && Actor->IsActive() && (pNearest == nullptr || Distance < Nearest))
        {
            pNearest = Actor.get();
            Nearest = Distance;
        }
    }

    if (pNearest != nullptr)
    {
        const tp::K_MATH::CVector Where = pNearest->GetPosition();
        capgras::Log("the nearest one is at (%.3f %.3f %.3f), %.3f m away, of kind 0x%X, %.2f m wide", Where.m_X, Where.m_Y, Where.m_Z, Nearest,
                     pNearest->GetKind(), pNearest->GetRadius());
    }
}

static StickInput GetStickTo(const tp::K_MATH::CVector& Way) noexcept
{
    return snow::FindStick(CameraManager::GetInstance().GetMatrix(), Way);
}

/** @brief Whether one of its blows meets something from now on until so many frames of its motion later. */
static bool IsAboutToHit(CActorHansel& Boss, float Frames)
{
    static constexpr float kStep = 1.0f;

    const auto Playing = Boss.GetPlayingNumber();

    for (float Ahead = 0.0f; Playing.has_value() && Ahead <= Frames; Ahead += kStep)
    {
        CAttacker::Hits Hits;

        if (Boss.GetAttacker().IsOn() && Boss.GetAttackHits(Hits, *Playing, Boss.GetMotionFrame() + Ahead))
        {
            return true;
        }
    }

    return false;
}

PlayerInput LevelViewTask::Hunt(uint8_t Held, const std::optional<tp::K_MATH::CVector>& AfterHunt, float DeltaSeconds)
{
    static constexpr float kNearEnough = 2.0f;
    static constexpr float kNearForMagic = 8.0f; // a mark is out of the reach of blows
    static constexpr float kBlowSeconds = 0.4f; // from one press of the button to the next
    static constexpr float kPressSeconds = 0.1f;
    static constexpr float kHoldSeconds = 1.2f; // so long another button is held, and
    static constexpr float kTurnSeconds = 0.2f; // for the first part of that it is let go, and the player turns to the enemy

    const snow::ActorPlayable& Player = *snow::PlayableManager::GetInstance().GetPlayer();
    std::optional<tp::K_MATH::CVector> Nearest;
    std::optional<tp::K_MATH::CVector> Boss;
    CActorHansel* pStriker = nullptr;
    bool IsMark = false;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        const tp::K_MATH::CVector Way = Actor->GetPosition() - Player.GetPosition();
        const bool IsPrey = (Actor->GetKind() & (CActor::Kind_Enemy | CActor::Kind_Unknown800)) != 0 && Actor->IsAlive() &&
                            Actor->GetHitBox() == std::nullopt; // a crate is of the same kind

        // The mark of a boss is there for some seconds only, so it comes first.
        if (IsPrey && Actor->GetClassNumber() == static_cast<int32_t>(ActorMan::ClassNumber::CADummy))
        {
            Nearest = Way;
            IsMark = true;
            break;
        }

        // So does a thing that the script waits to have struck: the shades that come meanwhile never end.
        if (IsPrey && Actor->GetClassNumber() == static_cast<int32_t>(ActorMan::ClassNumber::DamageDummy))
        {
            Nearest = Way;
            Boss.reset();
            pStriker = nullptr;
            break;
        }

        auto* const pHansel = dynamic_cast<CActorHansel*>(Actor.get());

        // Of two that take turns only the one without its guard: nothing hurts the other one.
        if (pHansel != nullptr && (pHansel->HasGuardUp() || pHansel->GetPhase() == CActorHansel::Phase::Statue))
        {
            continue;
        }

        if (IsPrey && (pHansel != nullptr || Actor->GetClassNumber() == static_cast<int32_t>(ActorMan::ClassNumber::GiantCycrops)))
        {
            Boss = Way;
            pStriker = pHansel;
        }
        else if (IsPrey && (!Nearest || tp::K_MATH::GetLength(Way) < tp::K_MATH::GetLength(*Nearest)))
        {
            Nearest = Way;
        }
    }

    // A boss before those who help it, of whom there is no end, but not before one who stands in the way.
    const bool IsInWay = Boss && Nearest && tp::K_MATH::GetLength(*Nearest) <= kNearEnough && tp::K_MATH::GetLength(*Boss) > kNearEnough;

    if (Boss && !IsMark && !IsInWay)
    {
        Nearest = Boss;
    }

    // Whoever plays sees a blow coming and evades it, if the magic for that is on the last button (--magic).
    static constexpr float kReachOfBlows = 7.0f;
    static constexpr float kFramesBefore = 10.0f;

    if (pStriker != nullptr && !IsMark && tp::K_MATH::GetLength(*Boss) < kReachOfBlows && IsAboutToHit(*pStriker, kFramesBefore))
    {
        PlayerInput Evade;
        Evade.m_Move = GetStickTo({ -Boss->m_Z, 0.0f, Boss->m_X });
        Evade.m_FightHeld =
            std::fmod(m_PlayedSeconds, kBlowSeconds) < kPressSeconds ? 1u << static_cast<uint32_t>(FightButton::Slot4) : 0u;

        return Evade;
    }

    // Magic goes where the camera looks, but to one that is locked: so it is locked first.
    if (IsMark && !Player.GetTargetFinder().IsLocked())
    {
        PlayerInput Lock;
        Lock.m_FightHeld = std::fmod(m_PlayedSeconds, kBlowSeconds) < kPressSeconds ? 1u << static_cast<uint32_t>(FightButton::LockOn) : 0u;

        return Lock;
    }

    // What somebody has left comes before the next one.
    if (const std::optional<tp::K_MATH::CVector> Lies = DropItems::GetInstance().FindOnGround(Player.GetPosition()))
    {
        PlayerInput Go;
        Go.m_Move = GetStickTo(*Lies - Player.GetPosition());

        return Go;
    }

    std::optional<tp::K_MATH::CVector> Animal;

    for (const ActionTarget& Target : ActionTargets::GetInstance().GetTargets())
    {
        static constexpr int32_t kBody = 8;   // the symbols of their markers
        static constexpr int32_t kCatches = 9;
        static constexpr float kNearToCatch = 5.0f; // nobody goes after one over a cliff

        if ((Target.m_Symbol != kBody && Target.m_Symbol != kCatches) || Target.m_Id != ActionTarget::kNoId)
        {
            continue;
        }

        if (ActionTargets::GetInstance().GetCurrent() == &Target)
        {
            PlayerInput Use;
            Use.m_bUsePressed = std::fmod(m_PlayedSeconds, kBlowSeconds) < DeltaSeconds;

            return Use;
        }

        const tp::K_MATH::CVector Way = Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) - Player.GetPosition();

        if (Target.m_Symbol == kCatches && tp::K_MATH::GetLength(Way) > kNearToCatch)
        {
            continue;
        }

        if (!Animal || tp::K_MATH::GetLength(Way) < tp::K_MATH::GetLength(*Animal))
        {
            Animal = Way;
        }
    }

    if (Animal)
    {
        PlayerInput Go;
        Go.m_Move = GetStickTo(m_Chase.GetWay(Player.GetPosition(), *Animal, DeltaSeconds));
        Go.m_bJumpPressed = m_Chase.Jumps();
        Go.m_bJumpHeld = m_Chase.Jumps();

        return Go;
    }

    if (IsMark)
    {
        // The lance lies on the first button and the blast on the second one, and the player learns the blast first.
        static constexpr int32_t kLance = 6;
        const FightButton Magic = GameProgress::GetInstance().HasMagic(kLance) ? FightButton::Slot1 : FightButton::Slot2;
        Held = static_cast<uint8_t>(1u << static_cast<uint32_t>(Magic));
    }

    PlayerInput Input;
    // What the script offers at the place where it is to go comes before enemies of whom there is no end, but not before a boss.
    const auto IsOffered = [&AfterHunt](const ActionTarget& Target)
    {
        const tp::K_MATH::CVector Between = Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) - *AfterHunt;

        return Target.m_Id != ActionTarget::kNoId && std::hypot(Between.m_X, Between.m_Z) <= kNearEnough;
    };

    const bool HasOffer =
        AfterHunt.has_value() && !Boss && !IsMark && std::ranges::any_of(ActionTargets::GetInstance().GetTargets(), IsOffered);
    const bool IsPlace = AfterHunt.has_value() && (!Nearest || HasOffer);

    if (IsPlace)
    {
        Nearest = *AfterHunt - Player.GetPosition();
        Nearest->m_Y = 0.0f; // the hands name no height
    }

    if (!Nearest)
    {
        return Input;
    }

    // What the script offers at that place is taken, once for each time that the button would be pressed.
    if (IsPlace && std::hypot(Nearest->m_X, Nearest->m_Z) <= kNearEnough && ActionTargets::GetInstance().GetCurrent() != nullptr)
    {
        Input.m_bUsePressed = IsTimeToUse(DeltaSeconds);

        return Input;
    }

    const bool LetsGo = Held != 0 && std::fmod(m_PlayedSeconds, kHoldSeconds) < kTurnSeconds;

    if ((LetsGo && !IsMark) || std::hypot(Nearest->m_X, Nearest->m_Z) > (IsMark ? kNearForMagic : kNearEnough))
    {
        Input.m_Move = GetStickTo(m_Chase.GetWay(Player.GetPosition(), *Nearest, DeltaSeconds));
        Input.m_bJumpPressed = m_Chase.Jumps();
        Input.m_bJumpHeld = m_Chase.Jumps();
    }
    else if (!IsPlace && Held != 0)
    {
        Input.m_FightHeld = LetsGo ? 0u : Held;
    }
    else if (!IsPlace && std::fmod(m_PlayedSeconds, kBlowSeconds) < kPressSeconds)
    {
        Input.m_FightHeld = 1u << static_cast<uint32_t>(FightButton::Light);
    }

    return Input;
}

bool LevelViewTask::IsTimeToUse(float DeltaSeconds) noexcept
{
    static constexpr float kReactionSeconds = 0.5f;

    m_FreeSeconds = CScriptMan::GetInstance().GetPause() == 0 ? m_FreeSeconds + DeltaSeconds : 0.0f;

    if (m_FreeSeconds <= kReactionSeconds)
    {
        return false;
    }

    m_FreeSeconds = 0.0f;

    return true;
}

PlayerInput LevelViewTask::FollowStory(float DeltaSeconds)
{
    static constexpr float kFightsWithin = 25.0f;
    static constexpr float kIsThere = 1.0f;
    static constexpr float kBelongsToIt = 6.0f; // from the mark to what is to be used there

    const tp::K_MATH::CVector Now = snow::PlayableManager::GetInstance().GetPlayer()->GetPosition();
    const std::optional<tp::K_MATH::CVector> Goal = Destinations::GetInstance().Find(Destinations::kStory);

    if (Goal.has_value() != m_StoryPlace.has_value() || (Goal && tp::K_MATH::GetLength(*Goal - *m_StoryPlace) > kBelongsToIt))
    {
        m_StoryPlace = Goal;
        const tp::K_MATH::CVector Place = Goal.value_or(tp::K_MATH::CVector{});
        capgras::Log(Goal ? "the story's mark is at (%.1f %.1f %.1f)" : "the story has no mark", Place.m_X, Place.m_Y, Place.m_Z);
    }

    const bool IsEnemyNear = std::ranges::any_of(ActorMan::GetInstance().GetActors(),
                                                 [&Now](const std::unique_ptr<CActor>& Actor)
                                                 {
                                                     return (Actor->GetKind() & CActor::Kind_Enemy) != 0 && Actor->IsAlive() &&
                                                            Actor->GetHitBox() == std::nullopt &&
                                                            tp::K_MATH::GetLength(Actor->GetPosition() - Now) < kFightsWithin;
                                                 });

    if (IsEnemyNear)
    {
        return Hunt(0, std::nullopt, DeltaSeconds);
    }

    PlayerInput Input;

    if (!Goal)
    {
        return Input;
    }

    const auto GetFlatLength = [](const tp::K_MATH::CVector& Way) { return std::hypot(Way.m_X, Way.m_Z); };
    const ActionTarget* const pOffer = ActionTargets::GetInstance().GetCurrent();

    if (pOffer != nullptr && GetFlatLength(pOffer->m_Place.GetColumn(tp::K_MATH::kTranslationColumn) - *Goal) < kBelongsToIt)
    {
        Input.m_bUsePressed = IsTimeToUse(DeltaSeconds);

        return Input;
    }

    if (GetFlatLength(*Goal - Now) > kIsThere)
    {
        Input.m_Move = GetStickTo(m_Chase.GetWay(Now, { Goal->m_X - Now.m_X, 0.0f, Goal->m_Z - Now.m_Z }, DeltaSeconds));
        Input.m_bJumpPressed = m_Chase.Jumps();
        Input.m_bJumpHeld = m_Chase.Jumps();
    }

    return Input;
}

PlayerInput LevelViewTask::GetHands(float DeltaSeconds) noexcept
{
    const std::vector<HandStep>& Hands = m_ModelChoice.m_Hands;

    // The way to a map takes a while that is not the same twice, and nobody moves behind the loading screen.
    if (!m_Way.IsEmpty() || !Hands.empty())
    {
        m_PlayedSeconds += LoadingScreen::GetInstance().IsVisible() ? 0.0f : DeltaSeconds;
        LogDeeds();
    }

    if (!m_Way.IsEmpty())
    {
        const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
        const PlayerInput Walking =
            pPlayer != nullptr && !LoadingScreen::GetInstance().IsVisible() ? m_Way.Update(*pPlayer, DeltaSeconds) : PlayerInput();

        return pPlayer != nullptr && m_Way.IsFighting() ? Hunt(0, std::nullopt, DeltaSeconds) : Walking;
    }

    if (Hands.empty())
    {
        return InputManager::GetInstance().GetPlayerInput();
    }

    PlayerInput Input;

    if (m_Hand < Hands.size() && Hands[m_Hand].m_Seconds <= m_PlayedSeconds)
    {
        const HandStep& Step = Hands[m_Hand++];
        Input = Step.m_Input;

        if (Step.m_Life)
        {
            static constexpr int32_t kPlayerDied = 210; // to the map's script, which the game's own end of the player will send

            GameProgress::GetInstance().SetLife(*Step.m_Life);

            if (*Step.m_Life <= 0)
            {
                ScriptCallbacks::GetInstance().AnnounceMessage(kPlayerDied);
            }
        }

        const snow::ActorPlayable& Player = *snow::PlayableManager::GetInstance().GetPlayer();
        const tp::K_MATH::CVector Place = Player.GetPosition();
        capgras::Log("%.2f s: the player is at (%.2f %.2f %.2f), in mode %d", m_PlayedSeconds, Place.m_X, Place.m_Y, Place.m_Z,
                     static_cast<int32_t>(Player.GetController().m_Mode));
        LogNearestActor(Place);
    }
    else if (m_Hand > 0)
    {
        Input = Hands[m_Hand - 1].m_Input;
        Input.m_bJumpPressed = false;
        Input.m_bUsePressed = false;
        Input.m_bSwitchPressed = false;
    }

    if (m_Hand > 0 && Hands[m_Hand - 1].m_bHunts && !Input.m_bSwitchPressed)
    {
        Input = Hunt(Hands[m_Hand - 1].m_Input.m_FightHeld, Hands[m_Hand - 1].m_AfterHunt, DeltaSeconds);
    }
    else if (m_Hand > 0 && Hands[m_Hand - 1].m_bFollows && !Input.m_bSwitchPressed)
    {
        Input = FollowStory(DeltaSeconds);
    }

    return Input;
}

void LevelViewTask::ChoosePicture(void) noexcept
{
    const tp::hid::Keyboard& Keys = InputManager::GetInstance().GetKeyboard();

    // Whoever plays hits a digit by mistake, and the light is gone: then it is F1 to F8, also in a game that the title has begun.
    const bool IsPlayed = m_bFollowsGame || IsPlaying();
    const uint32_t First = IsPlayed ? 1 : 0;
    const uint32_t FirstKey = static_cast<uint32_t>(IsPlayed ? KeyCode::F1 : KeyCode::Digit0);

    for (uint32_t Index = First; Index <= kFinishedPicture; ++Index)
    {
        if (Keys.IsPressed(static_cast<KeyCode>(FirstKey + Index - First)))
        {
            m_Shown = Index;
        }
    }
}

void LevelViewTask::SetFreeCamera(bool Value) noexcept
{
    if (Value && !m_bHasFreeCamera)
    {
        static constexpr float kNearest = 0.05f; // metres: most scenes begin their picture there, and one can fly up to a face

        const tp::rs::SceneCamera Camera = MakeCamera();
        const tp::K_MATH::CMatrix Place = tp::K_MATH::Inverse(Camera.m_View);
        const tp::K_MATH::CVector Back = Place.GetColumn(2);
        m_View.m_Position = Place.GetColumn(tp::K_MATH::kTranslationColumn);
        m_View.m_Yaw = std::atan2(Back.m_X, Back.m_Z) / kRadiansPerDegree;
        m_View.m_Pitch = std::asin(std::clamp(-Back.m_Y, -1.0f, 1.0f)) / kRadiansPerDegree;

        // What is left between that and the camera is its roll.
        const tp::K_MATH::CVector Right = (tp::K_MATH::Inverse(MakePlace(m_View)) * Place).GetColumn(0);
        m_FreeRoll = std::atan2(Right.m_Y, Right.m_X) / kRadiansPerDegree;
        m_FreeFieldOfView = Camera.m_VerticalFieldOfView;
        m_FreeNearClip = std::min(Camera.m_Near, kNearest);
        m_FreeFarClip = Camera.m_Far;
    }

    m_bHasFreeCamera = Value;
}

tp::K_MATH::CMatrix LevelViewTask::GetViewPlace(void) const noexcept
{
    return m_bHasFreeCamera ? MakePlace(m_View) * tp::K_MATH::MakeRotationZ(m_FreeRoll * kRadiansPerDegree) : MakePlace(m_View);
}

void LevelViewTask::MoveFreeCamera(float Speed, float DeltaSeconds)
{
    static constexpr float kDegreesPerPixel = 0.1f; // of the mouse, with the field of view of our own camera
    static constexpr float kZoomPerTurn = 0.9f;     // of the wheel
    static constexpr float kWheelTurn = 120.0f;     // Windows' WHEEL_DELTA
    static constexpr float kNarrowest = 5.0f * kRadiansPerDegree;
    static constexpr float kWidest = 100.0f * kRadiansPerDegree;
    static constexpr float kLevelsInSecond = 90.0f; // degrees

    const InputManager& Input = InputManager::GetInstance();
    const tp::hid::Keyboard& Keys = Input.GetKeyboard();
    const uint32_t Pad = Input.GetPad().GetHeld();
    const StickInput& Mouse = Input.GetPlayerInput().m_LookMouse;

    // Along the edges of the picture, however it lies, and slower the nearer it brings things.
    const float Turn = kDegreesPerPixel * m_FreeFieldOfView / kFieldOfView;
    const float Cosine = std::cos(m_FreeRoll * kRadiansPerDegree);
    const float Sine = std::sin(m_FreeRoll * kRadiansPerDegree);
    m_View.m_Yaw -= (Mouse.m_X * Cosine + Mouse.m_Y * Sine) * Turn;
    m_View.m_Pitch -= (Mouse.m_Y * Cosine - Mouse.m_X * Sine) * Turn;

    if (const int32_t Wheel = Input.IsWindowActive() ? Input.GetMouse().GetWheelTurn() : 0; Wheel != 0)
    {
        const float Zoom = std::pow(kZoomPerTurn, static_cast<float>(Wheel) / kWheelTurn);
        m_FreeFieldOfView = std::clamp(m_FreeFieldOfView * Zoom, kNarrowest, kWidest);
    }

    const float Up = Keys.IsHeld(KeyCode::E) || (Pad & tp::hid::PAD_RIGHT_TRIGGER) != 0 ? 1.0f : 0.0f;
    const float Down = Keys.IsHeld(KeyCode::Q) || (Pad & tp::hid::PAD_LEFT_TRIGGER) != 0 ? 1.0f : 0.0f;
    m_View.m_Position.m_Y += (Up - Down) * Speed;

    // C brings the horizon back.
    if (Keys.IsHeld(tp::hid::GetLetterKey('c')) || (Pad & tp::hid::PAD_LEFT_THUMB) != 0)
    {
        const float Step = kLevelsInSecond * DeltaSeconds;
        m_FreeRoll -= std::clamp(m_FreeRoll, -Step, Step);
    }
}

void LevelViewTask::AdvanceGame(float Seconds)
{
    m_Seconds += Seconds;
    ScreenFade::GetSceneInstance().Update(Seconds);
    CGameTask::GetInstance().Update(Seconds);

    if (m_bIsCollected && StageEnvironmentManager::GetInstance().HasStage())
    {
        UpdateEnvironment(Seconds);
    }
}

void LevelViewTask::MoveCamera(float DeltaSeconds)
{
    static constexpr float kWalkSpeed = 4.0f; // metres a second
    static constexpr float kFastFactor = 5.0f;
    static constexpr float kTurnSpeed = 90.0f; // degrees a second
    static constexpr float kSteepest = 90.0f;
    static constexpr float kStickEnd = 32768.0f;
    static constexpr float kStickDeadZone = 0.2f;

    if (m_bFramesModel)
    {
        FrameModel();
    }

    const tp::hid::Keyboard& Keys = InputManager::GetInstance().GetKeyboard();
    const tp::hid::PadRawState& Pad = InputManager::GetInstance().GetPadState();
    const auto GetAxis = [&Keys](KeyCode Plus, KeyCode Minus)
    { return (Keys.IsHeld(Plus) ? 1.0f : 0.0f) - (Keys.IsHeld(Minus) ? 1.0f : 0.0f); };
    const auto GetStick = [](int32_t Value)
    {
        const float Part = static_cast<float>(Value) / kStickEnd;

        return std::abs(Part) > kStickDeadZone ? Part : 0.0f;
    };

    const float Speed = kWalkSpeed * DeltaSeconds * (Keys.IsHeld(KeyCode::Shift) || Keys.IsHeld(KeyCode::LeftShift) ? kFastFactor : 1.0f);

    // Over a scene the arrows are for its time.
    if (m_bHasFreeCamera)
    {
        MoveFreeCamera(Speed, DeltaSeconds);
    }
    else
    {
        m_View.m_Yaw += GetAxis(KeyCode::Left, KeyCode::Right) * kTurnSpeed * DeltaSeconds;
        m_View.m_Pitch += GetAxis(KeyCode::Up, KeyCode::Down) * kTurnSpeed * DeltaSeconds;
    }

    m_View.m_Yaw -= GetStick(Pad.m_RightStickX) * kTurnSpeed * DeltaSeconds;
    m_View.m_Pitch += GetStick(Pad.m_RightStickY) * kTurnSpeed * DeltaSeconds;
    m_View.m_Pitch = std::clamp(m_View.m_Pitch, -kSteepest, kSteepest);

    const tp::K_MATH::CMatrix Turned = GetViewPlace();
    const float Forward = GetAxis(KeyCode::W, KeyCode::S) + GetStick(Pad.m_LeftStickY);
    const float Side = GetAxis(KeyCode::D, KeyCode::A) + GetStick(Pad.m_LeftStickX);
    m_View.m_Position = m_View.m_Position + Turned.GetColumn(2) * (-Forward * Speed) + Turned.GetColumn(0) * (Side * Speed);
    m_View.m_Position.m_Y += GetAxis(KeyCode::PageUp, KeyCode::PageDown) * Speed;

    if (Keys.IsPressed(KeyCode::Space) && GetModel() != nullptr)
    {
        PlayMotion(m_Motion + 1);
    }
}

tp::rs::SceneCamera LevelViewTask::MakeCamera(void) const
{
    const StageSettings& Surroundings = StageEnvironmentManager::GetInstance().GetSettings();

    if (HasGameCamera())
    {
        const CameraState& Camera = CameraManager::GetInstance().GetState();
        const auto [Near, Far] = CameraManager::GetInstance().GetClipPlanes().value_or(
            std::pair{ Surroundings.m_NearClip, Surroundings.m_FarClip });

        return { Camera.m_View, Camera.m_VerticalFieldOfView, Near, Far };
    }

    if (m_bHasFreeCamera)
    {
        return { tp::K_MATH::Inverse(GetViewPlace()), m_FreeFieldOfView, m_FreeNearClip, m_FreeFarClip };
    }

    return { tp::K_MATH::Inverse(MakePlace(m_View)), kFieldOfView, Surroundings.m_NearClip, Surroundings.m_FarClip };
}

void LevelViewTask::UpdateListener(void) const
{
    CAudioMan& Sound = CAudioMan::GetInstance();

    if (HasGameCamera())
    {
        const CameraState& Camera = CameraManager::GetInstance().GetState();
        const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
        const tp::K_MATH::CVector Player = pPlayer != nullptr ? pPlayer->GetPosition() : tp::K_MATH::CVector();
        Sound.UpdateListener(Camera.m_Eye, Camera.m_Forward, Camera.m_Up, pPlayer != nullptr ? &Player : nullptr);
        return;
    }

    const tp::K_MATH::CMatrix Camera = GetViewPlace();
    Sound.UpdateListener(m_View.m_Position, Camera.GetColumn(2) * -1.0f, Camera.GetColumn(1), nullptr);
}

/** @brief Without a player the camera's place counts. */
void LevelViewTask::UpdateEnvironment(float DeltaSeconds)
{
    StageEnvironmentManager& Environment = StageEnvironmentManager::GetInstance();
    const snow::ActorPlayable* const pPlayer = HasGameCamera() ? snow::PlayableManager::GetInstance().GetPlayer() : nullptr;

    // A scene chooses them itself, cut by cut, and gives them back at its end.
    if (!ScriptEventItem::GetInstance().IsWaiting())
    {
        const auto Change = EnvironmentAreas::GetInstance().Follow(pPlayer != nullptr ? pPlayer->GetPosition() : m_View.m_Position);

        // It starts where it is, without a way.
        const float Seconds = Change && m_bIsPlaced ? Change->m_Seconds : 0.0f;

        if (Change && Environment.ChangeToPattern(Change->m_Pattern, Seconds))
        {
            capgras::Log("surroundings of area %u, in this weather %u, within %.1f s", Change->m_Pattern, Environment.GetNumber(), Seconds);
        }

        m_bIsPlaced = true;
    }

    Environment.Update(DeltaSeconds);
    m_Surroundings.Update(m_Renderer, DeltaSeconds);
}

void LevelViewTask::StartScene(void)
{
    static constexpr size_t kSoundSlot = 7; // as in the scripts

    const std::string Name = std::exchange(m_ModelChoice.m_Scene, {});
    CEventMan::GetInstance().Load(Name.c_str());
    ScriptEventItem::GetInstance().Begin(0, "", {});

    if (m_ModelChoice.m_SceneCut == 0)
    {
        std::string Sound = "ma_" + Name;
        std::transform(Sound.begin(), Sound.end(), Sound.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
        ScriptSounds::GetInstance().PlayScene(Sound.c_str(), kSoundSlot, 1.0f, 0.0f);
    }
}

/** @brief For --strike-all: grown people get a life that they can lose, also those whom a script brings later. */
static void MakePeopleMortal(void)
{
    static constexpr int32_t kLife = 50; // as much as a few blows of a new player take

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        auto* const pPerson = dynamic_cast<CActorHumanNpc*>(Actor.get());

        if (pPerson != nullptr && pPerson->GetParameters() == nullptr)
        {
            pPerson->MakeMortal(kLife);
        }
    }
}

void LevelViewTask::UpdateScripts(float DeltaSeconds)
{
    if (m_bIsCollected && !m_ModelChoice.m_Scene.empty())
    {
        StartScene();
    }

    if (!m_bFollowsGame && !m_ModelChoice.m_bRunsScript)
    {
        ScriptEventItem::GetInstance().Update();
        ScreenFade::GetSceneInstance().Update(DeltaSeconds);

        // A scene that begins in the middle finds everything as the cuts before leave it.
        if (CEventMan::GetInstance().IsRunning() && m_ModelChoice.m_SceneCut > 0)
        {
            CEventMan::GetInstance().GoToCut(std::exchange(m_ModelChoice.m_SceneCut, 0));
        }
    }

    CScriptMan& Scripts = CScriptMan::GetInstance();
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool HasStarted = Scripts.GetPhase().GetStep() > PhaseScriptManager::Step::StartRuns && !Scripts.GetPhase().HasEnded();

    // For a short way to a place: --place says where the player goes as soon as the script is ready.
    if (m_ModelChoice.m_bMovesPlayer && m_ModelChoice.m_PackName.empty() && HasStarted && pPlayer != nullptr)
    {
        m_ModelChoice.m_bMovesPlayer = false;
        tp::K_MATH::CMatrix Place = tp::K_MATH::MakeRotationY(m_ModelChoice.m_Place.m_Yaw * kRadiansPerDegree);
        Place.SetColumn(tp::K_MATH::kTranslationColumn, m_ModelChoice.m_Place.m_Position);
        pPlayer->PlaceAt(Place, true);
        CSnowCamera::GetInstance().Follow(*pPlayer, pPlayer->GetPlayerNumber() == snow::PlayerSeed::kBoy);
        CameraManager::GetInstance().Update(0.0f);
    }

    // The map's script has taken book and magic away by now, if the story has not come so far.
    if ((HasStarted || !m_ModelChoice.m_bRunsScript) && pPlayer != nullptr)
    {
        const std::vector<int32_t> Magics = std::exchange(m_ModelChoice.m_Magics, {});

        for (size_t Slot = 0; Slot < Magics.size(); ++Slot)
        {
            GameProgress::GetInstance().GetData().m_bHasWhiteBook = 1;
            GameProgress::GetInstance().SetMagicSlot(static_cast<int32_t>(Slot), Magics[Slot]);
            GameProgress::GetInstance().SetMagic(Magics[Slot], true);
        }

        if (std::exchange(m_ModelChoice.m_bKnowsAll, false))
        {
            LearnAll();
        }
    }

    if (HasStarted && pPlayer != nullptr)
    {
        snow::PlayableManager::GetInstance().SetAlwaysStrikesAll(m_ModelChoice.m_bStrikesAll);

        if (snow::PlayableManager::GetInstance().DoesStrikeAll())
        {
            MakePeopleMortal();
        }

        for (const int32_t Group : std::exchange(m_ModelChoice.m_EnemyGroups, {}))
        {
            m_bLogsEnemies = true;
            ScriptActors::GetInstance().PutGroup(Group, true, 0.0f);
        }
    }

    if (!m_ModelChoice.m_Call.empty() && HasStarted && pPlayer != nullptr && (m_ModelChoice.m_SecondsToCall -= DeltaSeconds) <= 0.0f)
    {
        ScriptCallbacks::GetInstance().Request(m_ModelChoice.m_Call.c_str());
        m_ModelChoice.m_Call.clear();
        m_bLogsLedPeople = true;
    }

    // What the first script says would be lost if the texts were not there.
    if (!GameWindows::GetInstance().IsLoading())
    {
        Scripts.Update(DeltaSeconds);
    }
}

/** @brief For looks at the menus: the book, or Kaine's own menus in her maps, all magic, all words, and every page about playing. */
void LevelViewTask::LearnAll(void) const
{
    static constexpr int32_t kMagics = 13;
    static constexpr int32_t kTutorials = 128;

    GameProgress& Progress = GameProgress::GetInstance();
    const bool IsKaineMap = m_MapName.starts_with("E_") || m_MapName.starts_with("e_");
    Progress.GetData().m_bHasWhiteBook = IsKaineMap ? 0 : 1;
    Progress.GetData().m_bIsKaineStory = IsKaineMap ? 1 : 0;

    for (int32_t Magic = 0; Magic < kMagics; ++Magic)
    {
        Progress.SetMagic(Magic, true);
    }

    for (int32_t Tutorial = 0; Tutorial < kTutorials; ++Tutorial)
    {
        Progress.SetTutorialSeen(Tutorial);
    }

    std::ranges::fill(Progress.GetData().m_Words, UINT64_MAX);
}

void LevelViewTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    CGameTask& Game = CGameTask::GetInstance();
    const float GameSeconds = m_bIsHeld ? 0.0f : Frame.m_DeltaSeconds;
    m_DeltaSeconds = Frame.m_DeltaSeconds;
    m_Seconds += GameSeconds;
    CEventMan::GetInstance().SetShaderTime(m_Seconds);

    if (!m_bIsPrepared)
    {
        m_bIsPrepared = true;
        m_bHasFailed = !Prepare();

        if (HasMap())
        {
            GameWindows::GetInstance().Load(m_Language);
        }

        if (!m_MapName.empty())
        {
            if (!m_ModelChoice.m_Player.empty())
            {
                snow::PlayableManager::GetInstance().Choose(m_ModelChoice.m_Player, 0);
                Game.KeepPlayer();
            }

            GameSaveData& Data = GameProgress::GetInstance().GetData();
            Data.m_Weapon = m_ModelChoice.m_Weapon.value_or(Data.m_Weapon);
            Data.m_bHasWhiteBook = m_ModelChoice.m_bHasBook ? 1 : Data.m_bHasWhiteBook;

            if (m_ModelChoice.m_bHasKaine)
            {
                CompanionMan::GetInstance().SetPresent(CompanionMan::Who::Kaine, true);
            }

            // Else the player's settings have said so.
            if (m_ModelChoice.m_bDashesByItself)
            {
                snow::PlayableManager::GetInstance().SetDashesByItself(true);
            }

            for (const int32_t Flag : m_Flags)
            {
                GameProgress::GetInstance().SetFlag(GameProgress::Set::Game, Flag, true);
            }

            GameProgress::GetInstance().AddMoney(m_Money);

            if (m_PlayerLevel > 0)
            {
                CPlayerParam::Get(0).SetLevel(m_PlayerLevel - 1, true, true);
            }

            for (const auto& [Thing, Count] : m_Things)
            {
                if (const int32_t Weapon = WeaponMan::GetWeaponOfItem(Thing); Weapon >= 0)
                {
                    Data.m_WeaponLevels[Weapon] = static_cast<int8_t>(WeaponMan::GetLevelOfItem(Thing));
                }
                else
                {
                    GameProgress::GetInstance().SetItemCount(Thing, Count);
                }
            }

            if (m_ModelChoice.m_bRunsScript)
            {
                CScriptMan::GetInstance().StartPhase(CScriptMan::FindName(m_MapName).c_str(), m_ModelChoice.m_Entrance.value_or(0));
            }
            else
            {
                Game.LoadMap(m_MapName.c_str(), m_ModelChoice.m_Entrance);
            }
        }

        if (!m_ModelChoice.m_Effect.empty())
        {
            SnowEffectMan::GetInstance().LoadCommon();
        }

        if (!m_ModelChoice.m_PackName.empty())
        {
            m_ModelPack = tp::fwk::ResourceManager::GetInstance().Load(m_ModelChoice.m_PackName.c_str());
        }
    }

    m_bHasFailed = m_bHasFailed || (!m_bOutlivesMaps && (Game.HasFailed() || CScriptMan::GetInstance().HasFailed()));

    if (m_bHasFailed)
    {
        return;
    }

    const bool IsLoading = (m_ModelPack && m_ModelPack->IsLoading()) || StageEnvironmentManager::GetInstance().IsLoading() ||
                           GameWindows::GetInstance().IsLoading() ||
                           snow::app_physics_bone_manager::GetInstance().IsLoading();

    if (!m_bIsCollected && (!HasMap() || Game.IsMapRunning()) && !IsLoading && !CScriptMan::GetInstance().IsChangingMap())
    {
        if (HasMap())
        {
            m_Background.Collect();
            const tp::K_MATH::BoundingBox& Whole = m_Background.GetBox(); // to begin in the middle of it
            m_View = m_Start.value_or(ViewPoint{ (Whole.m_Min + Whole.m_Max) * 0.5f });

            if (m_ModelChoice.m_bIsOnFloor)
            {
                PutModelOnFloor();
            }
        }

        if (m_Stage && !StageEnvironmentManager::GetInstance().SetStage(*m_Stage))
        {
            capgras::Log("there is no stage %u", static_cast<uint32_t>(*m_Stage));
        }

        CreateModel();
        m_bIsCollected = true;

        if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
            pPlayer != nullptr && m_ModelChoice.m_bDrawsWeapon)
        {
            pPlayer->SetWeaponInHand(true);
        }

        if (m_Radio)
        {
            RadioWindow::GetInstance().Set(*std::exchange(m_Radio, std::nullopt));
        }

        if (m_Talk)
        {
            CTalkWindow::GetInstance().SetWindowKind(m_TalkKind);
            CTalkWindow::GetInstance().Start(*std::exchange(m_Talk, std::nullopt));
        }

        if (m_Caption)
        {
            ScriptCaptions& Captions = ScriptCaptions::GetInstance();

            if (Captions.NeedsBoard(*m_Caption))
            {
                Captions.GetBoard().Open(false);
            }

            Captions.Start(*std::exchange(m_Caption, std::nullopt));
        }

        if (!m_Info.empty())
        {
            MapInfoWindow::GetInstance().Open(m_Info.front(), std::span<const int32_t>(m_Info).subspan(1));
            m_Info.clear();
        }
    }

    ChoosePicture();

    if (m_bHasFreeCamera)
    {
        MoveCamera(Frame.m_DeltaSeconds);
    }
    else if (IsPlaying())
    {
        Game.SetPlayerInput(GetHands(Frame.m_DeltaSeconds));
        m_View.m_Position = snow::PlayableManager::GetInstance().GetPlayer()->GetPosition(); // whose surroundings count
    }
    else if (!m_bFollowsGame)
    {
        MoveCamera(Frame.m_DeltaSeconds);
    }

    if (!m_bFollowsGame || IsPlaying())
    {
        UpdateListener();
    }

    if (m_bIsCollected && !m_ModelChoice.m_Effect.empty())
    {
        KeepEffect();
    }

    const char* const pPhase = CScriptMan::GetInstance().GetPhaseName();
    GameWindows::GetInstance().Update(GameSeconds, pPhase[0] != '\0' ? pPhase : m_MapName.c_str());

    if (!m_bIsHeld)
    {
        UpdateScripts(Frame.m_DeltaSeconds);
    }

    // A script has asked for the next map. What is drawn goes before the level that it was made from, and not while the last picture is
    // still being drawn on the other thread.
    if (m_bIsCollected && CScriptMan::GetInstance().IsChangingMap())
    {
        GxRenderSystem::GetInstance().GetDevice().WaitIdle();
        m_EffectMeshes.Clear();
        m_Background.Clear();
        GameWindows::GetInstance().CloseAll();
        m_bIsCollected = false;
    }

    const auto Begin = std::chrono::steady_clock::now();

    if (!m_bIsHeld)
    {
        Game.Update(Frame.m_DeltaSeconds);
    }

    const std::chrono::duration<double, std::milli> Taken = std::chrono::steady_clock::now() - Begin;
    LogLedPeople(Frame.m_DeltaSeconds);
    LogPeople(Frame.m_DeltaSeconds, Taken.count());

    if (m_bIsCollected)
    {
        m_Background.Update();
    }

    // Behind the game, so that the light of a scene's cut comes with its camera.
    if (m_bIsCollected && StageEnvironmentManager::GetInstance().HasStage())
    {
        UpdateEnvironment(GameSeconds);
    }

    // Without a map the game stands still, but a character alone shall move.
    if (!HasMap())
    {
        CGameTask::UpdateActors(Frame.m_DeltaSeconds);
    }
}

/** @brief For tests, with --people: how many of those with the same plan have gone somewhere, and what the game's part of a frame takes. */
void LevelViewTask::LogPeople(float Seconds, double Milliseconds)
{
    static constexpr float kInterval = 10.0f;
    static constexpr float kMoved = 0.5f; // metres
    static constexpr const char* kPlans[] = { "stay", "wander", "go between two places", "circle" };

    if (!m_ModelChoice.m_bWatchesPeople)
    {
        return;
    }

    if (m_GameFrames == 0)
    {
        m_PeopleSince = std::chrono::steady_clock::now();
    }

    m_PeopleSeconds += Seconds;
    m_GameMilliseconds += Milliseconds;
    ++m_GameFrames;

    if (m_PeopleSeconds < kInterval)
    {
        return;
    }

    for (size_t Plan = 0; Plan < std::size(kPlans); ++Plan)
    {
        int32_t Count = 0;
        int32_t Moved = 0;
        float Way = 0.0f;

        for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
        {
            const auto* const pPerson = dynamic_cast<const CActorHumanNpc*>(Actor.get());

            if (pPerson == nullptr || static_cast<size_t>(pPerson->GetPlan().m_Kind) != Plan)
            {
                continue;
            }

            const tp::K_MATH::CVector Now = pPerson->GetPosition();
            const auto [Known, IsNew] = m_PeopleBefore.try_emplace(pPerson, Now);
            const float Distance = std::hypot(Now.m_X - Known->second.m_X, Now.m_Z - Known->second.m_Z);

            if (Plan != 0 && !IsNew && Distance <= kMoved)
            {
                capgras::Log("somebody who should %s is still at (%.2f %.2f %.2f), %s", kPlans[Plan], Now.m_X, Now.m_Y, Now.m_Z,
                             pPerson->IsSolid() ? "in everybody's way" : "in nobody's way");
                LogNearestActor(Now, pPerson);
            }

            m_PeopleBefore[pPerson] = Now;
            ++Count;
            Moved += Distance > kMoved ? 1 : 0;
            Way += Distance;
        }

        if (Count > 0)
        {
            capgras::Log("people who %s: %d, %d have moved, %.1f m all together", kPlans[Plan], Count, Moved, Way);
        }
    }

    const std::chrono::duration<double, std::milli> Whole = std::chrono::steady_clock::now() - m_PeopleSince;
    capgras::Log("the game's part of a frame: %.2f ms; a whole one, with its picture: %.2f ms; over %d frames",
                 m_GameMilliseconds / m_GameFrames, Whole.count() / m_GameFrames, m_GameFrames);
    m_PeopleSeconds = 0.0f;
    m_GameMilliseconds = 0.0;
    m_GameFrames = 0;
}

/**
 * @brief For tests, with --call or --people: how whoever a script leads gets on. Their feet do not slide if the lower one of the two stays
 * where it is while they go on.
 */
void LevelViewTask::LogLedPeople(float Seconds)
{
    static constexpr float kInterval = 0.5f;

    if (!m_bLogsLedPeople && !m_ModelChoice.m_bWatchesPeople)
    {
        return;
    }

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        auto* const pPerson = dynamic_cast<CActorVehicle*>(Actor.get());

        if (pPerson == nullptr || !pPerson->IsLed() || !pPerson->GetMotion().IsCreated())
        {
            continue;
        }

        const tp::K_MATH::CVector Now = pPerson->GetPosition();
        const tp::K_MATH::CVector Step = pPerson->GetMotion().GetRootStep(0).GetColumn(tp::K_MATH::kTranslationColumn);
        const auto Known = std::find_if(m_LedPeople.begin(), m_LedPeople.end(),
                                        [pPerson](const LedPerson& Other) { return Other.m_pWho == pPerson; });
        const std::array<tp::K_MATH::CVector, 2> Feet = {
            pPerson->GetBonePlace(pPerson->FindBone("LEFTFOOT")).GetColumn(tp::K_MATH::kTranslationColumn),
            pPerson->GetBonePlace(pPerson->FindBone("RIGHTFOOT")).GetColumn(tp::K_MATH::kTranslationColumn)
        };
        const LedPerson New = { .m_pWho = pPerson, .m_Last = Now, .m_Feet = Feet };
        LedPerson& One = Known != m_LedPeople.end() ? *Known : m_LedPeople.emplace_back(New);
        const size_t Lower = Feet[0].m_Y <= Feet[1].m_Y ? 0 : 1;

        One.m_Seconds += Seconds;
        One.m_Way += std::hypot(Now.m_X - One.m_Last.m_X, Now.m_Z - One.m_Last.m_Z);
        One.m_MotionWay += std::hypot(Step.m_X, Step.m_Z);
        One.m_FootWay += std::hypot(Feet[Lower].m_X - One.m_Feet[Lower].m_X, Feet[Lower].m_Z - One.m_Feet[Lower].m_Z);
        One.m_Last = Now;
        One.m_Feet = Feet;

        if (One.m_Seconds >= kInterval)
        {
            capgras::Log("led: at (%.2f %.2f %.2f), %.3f m in %.2f s, the motion %.3f m, the lower foot %.3f m", Now.m_X, Now.m_Y, Now.m_Z,
                         One.m_Way, One.m_Seconds, One.m_MotionWay, One.m_FootWay);
            One = New;
        }
    }
}

void LevelViewTask::LogCounts(void) const
{
    const tp::rs::System::SceneCounts& Counts = m_Renderer.GetCounts();
    capgras::Log("the camera sees %u of %u meshes, at %u of %u places, with %u triangles; all of it at the finest level has %u; "
                 "%u meshes throw a shadow",
                 Counts.m_SeenMeshes, Counts.m_Meshes, Counts.m_SeenPlaces, Counts.m_Places, Counts.m_SeenTriangles, Counts.m_Triangles,
                 Counts.m_Casters);
}

/** @brief A colour over the picture that a scene or a script puts there. Retail draws it as a sprite of its user interface, `common_fade`. */
void LevelViewTask::RecordFade(tp::rhi::CommandList& List, const tp::gx::PictureTarget& Picture, const ScreenFade& Fade,
                               FadeConstants& Constants, uint32_t FrameSlot)
{
    if (Fade.GetCover() <= 0.0f)
    {
        return;
    }

    const float Colour = Fade.IsWhite() ? 1.0f : 0.0f;
    const auto Set = RefPtr<tp::rhi::DescriptorSet>::Adopt(new tp::rhi::DescriptorSet());
    Set->SetConstants(0, tp::rhi::StageMask_Pixel, Constants.Write(FrameSlot, { Colour, Colour, Colour, Fade.GetCover() }));

    Picture.Begin(List);
    List.SetPipelineState(*m_FadePicture);
    List.SetDescriptorSet(*Set);
    List.Draw(kFullScreenVertices);
    List.EndRenderPass();
    List.ResetDescriptorSet(*Set);
}

void LevelViewTask::RecordPicture(tp::rhi::CommandList& List, const tp::rhi::SwapchainDesc& Window)
{
    const auto Set = RefPtr<tp::rhi::DescriptorSet>::Adopt(new tp::rhi::DescriptorSet());

    for (uint32_t Index = 0; Index < tp::rs::System::kGBufferCount; ++Index)
    {
        Set->SetTexture(Index, tp::rhi::StageMask_Pixel, m_Renderer.GetGBuffer(Index));
    }

    Set->SetTexture(tp::rs::System::kGBufferCount, tp::rhi::StageMask_Pixel, m_Renderer.GetDepth());
    Set->SetTexture(tp::rs::System::kGBufferCount + 1, tp::rhi::StageMask_Pixel, m_Renderer.GetLight());

    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    List.BeginRenderPass(GxRenderSystem::GetInstance().GetBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    List.SetPipelineState(*m_Pictures[m_Shown]);
    List.SetDescriptorSet(*Set);
    List.Draw(kFullScreenVertices);
    List.EndRenderPass();
    List.ResetDescriptorSet(*Set);
}

void LevelViewTask::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_bIsCollected)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];
    std::vector<tp::gx::SceneMesh*> Meshes;
    const std::span<const std::unique_ptr<tp::gx::SceneMesh>> Background = m_Background.GetMeshes();
    std::transform(Background.begin(), Background.end(), std::back_inserter(Meshes), [](const auto& Mesh) { return Mesh.get(); });

    const auto AddActor = [&Meshes](const CActor* pActor)
    {
        const auto* const pWithModel = dynamic_cast<const CActorModelBase*>(pActor);

        if (pWithModel != nullptr && pWithModel->IsShown() && pWithModel->GetMesh() != nullptr)
        {
            Meshes.push_back(pWithModel->GetMesh());
        }
    };

    CGameTask::GetInstance().Draw();
    AddActor(snow::PlayableManager::GetInstance().GetPlayer());

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        AddActor(pPlayer->GetWeapons().GetCurrent());
    }

    if (const snow::ActorPlayable* const pBuddy = snow::PartnerSwitch::GetInstance().GetBuddy())
    {
        AddActor(pBuddy);
        AddActor(pBuddy->GetWeapons().GetCurrent());
    }

    AddActor(snow::PlayableManager::GetInstance().GetBook());

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        AddActor(Actor.get());
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);

    tp::rs::SceneLights Lights;
    m_Surroundings.SetLights(Lights, m_Ev);
    m_Background.SetLamps(Lights);

    const tp::rs::SceneCamera Camera = MakeCamera();
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    Effects.Draw(Camera, static_cast<float>(Window.m_Width) / static_cast<float>(Window.m_Height));
    m_Renderer.SetEffects(&Effects.GetDrawLists(), &Effects.GetTextures());
    m_EffectMeshes.Update(Effects, m_Seconds, Meshes);

    // The solver leaves out the lamps of effects, as retail's does: it wants a switch that none of them has on (0x14071DE30, read).
    m_Background.LightSurfaces(List, Lights, MakeGiSettings(StageEnvironmentManager::GetInstance().GetSettings()), Camera.m_View);
    Effects.AddLamps(Lights);
    Lights.m_Decals = AppDecalManager::GetInstance().GetDecals();

    m_Renderer.SetClipBoxes(BgManager::GetInstance().FindHiddenBoxes(
        tp::K_MATH::Inverse(Camera.m_View).GetColumn(tp::K_MATH::kTranslationColumn)));

    // What the scene's camera has in focus is nowhere in particular for another one.
    if (m_bHasFreeCamera)
    {
        m_Renderer.GetPfxSettings().m_Dof.m_bEnabled = false;
    }

    if (m_Renderer.Record(List, Meshes, Lights, Camera, m_Seconds, m_DeltaSeconds, Window.m_Width, Window.m_Height))
    {
        if (m_Shown == kFinishedPicture)
        {
            const tp::gx::PictureTarget& Picture = m_Renderer.GetPicture();
            const auto FrameSlot = static_cast<uint32_t>(Frame.m_Index % kFramesInFlight);
            GameWindows& Windows = GameWindows::GetInstance();

            // The fades cover what is there while one plays, but no talk and no caption.
            Windows.Record(List, Picture, Frame.m_Index, GameWindows::Side::BelowFade);
            RecordFade(List, Picture, ScreenFade::GetSceneInstance(), m_SceneFadeColour, FrameSlot);
            RecordFade(List, Picture, ScreenFade::GetInstance(), m_FadeColour, FrameSlot);
            Windows.Record(List, Picture, Frame.m_Index, GameWindows::Side::AboveFade);

            m_Renderer.RecordOutput(List, Graphics.GetBackBufferTargets(), Window.m_Width, Window.m_Height);
        }
        else
        {
            RecordPicture(List, Window);
        }

        if (m_DrawnFrames == 0)
        {
            LogCounts();
        }

        ++m_DrawnFrames;
    }

    Graphics.GetDevice().ExecuteCommandList(List);
}

/** @brief The render system is idle by now, so nothing recorded is still in use. */
bool LevelViewTask::OnFinalize(void)
{
    GameWindows::GetInstance().Finalize();
    m_Background.Clear();
    m_EffectMeshes.Clear();
    SnowEffectMan::GetInstance().Finalize();
    ActorMan::GetInstance().DeleteAll();
    m_ModelPack.Reset();
    tp::gi::GiManager::GetInstance().Finalize();
    m_Renderer.Finalize();
    m_Lists = {};
    m_Pictures = {};
    m_FadePicture = {};
    m_FadeColour = {};
    m_SceneFadeColour = {};
    m_Sampler.Reset();

    return true;
}
