#include "LevelViewTask.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>

#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/BgManager.h"
#include "game/CGameTask.h"
#include "game/CLightMan.h"
#include "game/CollisionWorld.h"
#include "game/EnvironmentAreas.h"
#include "game/InputManager.h"
#include "game/PlayableManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gi/ResEnlightenLightmapUV.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxRenderSystem;
using tp::hid::KeyCode;
using tp::rhi::RefPtr;

static constexpr uint32_t kListMemorySize = 0x800000;
static constexpr uint32_t kFullScreenVertices = 3;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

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
)hlsl";

LevelViewTask::LevelViewTask(std::string MapName, std::optional<ViewPoint> Start, uint32_t Shown, std::optional<float> Ev,
                             std::optional<StageId> Stage, ModelChoice Model)
    : m_MapName(std::move(MapName)), m_Start(Start), m_Shown(std::min(Shown, kFinishedPicture)), m_Ev(Ev), m_Stage(Stage),
      m_ModelChoice(std::move(Model))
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

    for (RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    // A model alone can be put into the light of a stage too. Without one it is shown as it is, without a curve.
    StageEnvironmentManager::GetInstance().LoadFiles();
    m_Renderer.GetPfxSettings().m_DisplayMap.m_Kind = tp::gx::DisplayMapKind::None;

    return m_Renderer.Initialize(Device);
}

void LevelViewTask::CollectMeshes(void)
{
    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const BgManager& Background = BgManager::GetInstance();
    std::vector<size_t> PartCounts(static_cast<size_t>(tp::rs::MaterialPass::Count));

    const tp::res::ResourcePack* Lighting = Background.GetLighting();
    size_t LightmapCount = 0;

    const auto Add = [&](const tp::res::ResourcePack& Pack, std::span<const tp::K_MATH::CMatrix> Worlds, tp::gx::SceneMesh::Kind MeshKind,
                         const tp::gx::MeshLightmap* Lightmap)
    {
        auto Mesh = std::make_unique<tp::gx::SceneMesh>();

        if (!Mesh->Initialize(Device, Pack, Worlds, MeshKind, Lightmap))
        {
            capgras::Log("%s cannot be drawn", Pack.GetName().GetText());
            return;
        }

        for (uint32_t Pass = 0; Pass < PartCounts.size(); ++Pass)
        {
            PartCounts[Pass] += Mesh->GetPartCount(Pass);
        }

        m_Whole.Add(Mesh->GetWorldBox());
        m_Meshes.push_back(std::move(Mesh));
    };

    for (const std::unique_ptr<BgManager::StaticMesh>& Source : Background.GetStaticMeshes())
    {
        tp::gx::MeshLightmap Lightmap;
        const bool HasLightmap = Lighting != nullptr && tp::gi::FindMeshLightmap(*Lighting, Source->m_Id, Lightmap);
        LightmapCount += HasLightmap ? 1 : 0;
        Add(*Source->m_Pack, { &Source->m_World, 1 }, tp::gx::SceneMesh::Kind::Fixed, HasLightmap ? &Lightmap : nullptr);
    }

    for (const auto& [Hash, Source] : Background.GetInstancedMeshes())
    {
        std::vector<tp::K_MATH::CMatrix> Worlds;

        for (const BgManager::InstancedMesh::Instance& Place : Source.m_Instances)
        {
            Worlds.push_back(Place.m_World);
        }

        Add(*Source.m_Pack, Worlds, tp::gx::SceneMesh::Kind::Instanced, nullptr);
    }

    m_View = m_Start.value_or(ViewPoint{ (m_Whole.m_Min + m_Whole.m_Max) * 0.5f });
    capgras::Log("%s: %zu meshes from (%.1f %.1f %.1f) to (%.1f %.1f %.1f); draws: pre-Z %zu, G-buffer %zu, transparent %zu, "
                 "distorting %zu; %zu meshes with a lightmap",
                 m_MapName.c_str(), m_Meshes.size(), m_Whole.m_Min.m_X, m_Whole.m_Min.m_Y, m_Whole.m_Min.m_Z, m_Whole.m_Max.m_X,
                 m_Whole.m_Max.m_Y, m_Whole.m_Max.m_Z, PartCounts[0], PartCounts[1], PartCounts[4], PartCounts[5], LightmapCount);
}

/** @brief The highest floor at the model's place: under a roof or a bridge the height has to be given. */
void LevelViewTask::PutModelOnFloor(void)
{
    tp::K_MATH::CVector& Place = m_ModelChoice.m_Place.m_Position;
    Place.m_Y = m_Whole.m_Max.m_Y;

    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, 0.0f, m_Whole.m_Max.m_Y - m_Whole.m_Min.m_Y);
    Place.m_Y = Floor.m_bHit ? Floor.m_Point.m_Y : 0.0f;
    capgras::Log(Floor.m_bHit ? "the floor at (%.1f %.1f) is at %.2f" : "no floor at (%.1f %.1f), so the model stands at %.2f", Place.m_X,
                 Place.m_Z, Place.m_Y);
}

void LevelViewTask::AddShadowLight(const SpotLight& Source)
{
    tp::gx::SpotLightDescription Description;
    Description.m_Position = Source.m_Position;
    Description.m_Direction = Source.m_Direction;
    std::copy_n(Source.m_Color, std::size(Description.m_Color), Description.m_Color);
    Description.m_Range = Source.m_Range;
    Description.m_Intensity = Source.m_Intensity;
    Description.m_InnerAngle = Source.m_InnerAngle;
    Description.m_OuterAngle = Source.m_OuterAngle;
    Description.m_ConstantBias = Source.m_ConstantBias;
    Description.m_SlopeScaleBias = Source.m_SlopeScaleBias;
    Description.m_NormalOffsetScale = Source.m_NormalOffsetScale;
    Description.m_CameraBias = Source.m_CameraBias;
    Description.m_MapSize = Source.m_ShadowMapSize;

    auto Light = std::make_unique<tp::gx::SceneSpotLight>();

    if (Light->Initialize(GxRenderSystem::GetInstance().GetDevice(), Description))
    {
        capgras::Log("spot light with a shadow of %u at (%.1f %.1f %.1f) to (%.2f %.2f %.2f), range %.1f, intensity %.1f",
                     Description.m_MapSize, Source.m_Position.m_X, Source.m_Position.m_Y, Source.m_Position.m_Z, Source.m_Direction.m_X,
                     Source.m_Direction.m_Y, Source.m_Direction.m_Z, Source.m_Range, Source.m_Intensity);
        m_SpotLights.push_back(std::move(Light));
    }
}

void LevelViewTask::CollectLights(void)
{
    const CLightMan& Lamps = CLightMan::GetInstance();

    for (const PointLight& Source : Lamps.GetPointLights())
    {
        tp::rs::GroupLight& Light = m_Lights.emplace_back();
        Light.m_Position = Source.m_Position;
        std::copy_n(Source.m_Color, std::size(Light.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
    }

    for (const SpotLight& Source : Lamps.GetSpotLights())
    {
        if (Source.m_bCastsShadow)
        {
            AddShadowLight(Source);
            continue;
        }

        tp::rs::GroupLight& Light = m_Lights.emplace_back();
        Light.m_Position = Source.m_Position;
        Light.m_Direction = Source.m_Direction;
        std::copy_n(Source.m_Color, std::size(Light.m_Color), Light.m_Color);
        Light.m_Range = Source.m_Range;
        Light.m_Intensity = Source.m_Intensity;
        Light.m_InnerAngle = Source.m_InnerAngle;
        Light.m_OuterAngle = Source.m_OuterAngle;
        Light.m_bIsSpot = true;
    }

    for (const tp::rs::GroupLight& Light : m_Lights)
    {
        capgras::Log("%s light at (%.1f %.1f %.1f), range %.1f, intensity %.1f", Light.m_bIsSpot ? "spot" : "point", Light.m_Position.m_X,
                     Light.m_Position.m_Y, Light.m_Position.m_Z, Light.m_Range, Light.m_Intensity);
    }

    if (!Lamps.GetRectangleLights().empty())
    {
        capgras::Log("%zu rectangle lights are not drawn yet", Lamps.GetRectangleLights().size());
    }
}

static tp::K_MATH::CMatrix MakePlace(const ViewPoint& Point) noexcept
{
    tp::K_MATH::CMatrix Place =
        tp::K_MATH::MakeRotationY(Point.m_Yaw * kRadiansPerDegree) * tp::K_MATH::MakeRotationX(Point.m_Pitch * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Point.m_Position);

    return Place;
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
        Order.m_bLoops = true;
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

    if (!m_Start)
    {
        m_View = { m_ModelChoice.m_Place.m_Position + kBefore };
    }
}

void LevelViewTask::LookOverPlayer(void)
{
    static constexpr tp::K_MATH::CVector kBehind = { 0.0f, 1.9f, -4.0f }; // seen from the player, who looks along z
    static constexpr float kHalfTurn = 180.0f;
    static constexpr float kDown = -8.0f;

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    const tp::K_MATH::CMatrix& Place = pPlayer->GetMatrix();
    const tp::K_MATH::CVector Ahead = Place.GetColumn(2);
    const tp::K_MATH::CVector Feet = pPlayer->GetPosition();
    capgras::Log("the player stands at (%.2f %.2f %.2f), %s", Feet.m_X, Feet.m_Y, Feet.m_Z,
                 pPlayer->GetFloor().m_bHit ? "on the floor" : "without a floor");

    if (!m_Start)
    {
        m_View = { tp::K_MATH::Transform(Place, kBehind), atan2f(Ahead.m_X, Ahead.m_Z) / kRadiansPerDegree + kHalfTurn, kDown };
    }
}

void LevelViewTask::MoveCamera(float DeltaSeconds)
{
    static constexpr float kWalkSpeed = 4.0f; // metres a second
    static constexpr float kFastFactor = 5.0f;
    static constexpr float kTurnSpeed = 90.0f; // degrees a second
    static constexpr float kSteepest = 89.0f;
    static constexpr float kStickEnd = 32768.0f;
    static constexpr float kStickDeadZone = 0.2f;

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
    m_View.m_Yaw += (GetAxis(KeyCode::Left, KeyCode::Right) - GetStick(Pad.m_RightStickX)) * kTurnSpeed * DeltaSeconds;
    m_View.m_Pitch += (GetAxis(KeyCode::Up, KeyCode::Down) + GetStick(Pad.m_RightStickY)) * kTurnSpeed * DeltaSeconds;
    m_View.m_Pitch = std::clamp(m_View.m_Pitch, -kSteepest, kSteepest);

    const tp::K_MATH::CMatrix Turned =
        tp::K_MATH::MakeRotationY(m_View.m_Yaw * kRadiansPerDegree) * tp::K_MATH::MakeRotationX(m_View.m_Pitch * kRadiansPerDegree);
    const float Forward = GetAxis(KeyCode::W, KeyCode::S) + GetStick(Pad.m_LeftStickY);
    const float Side = GetAxis(KeyCode::D, KeyCode::A) + GetStick(Pad.m_LeftStickX);
    m_View.m_Position = m_View.m_Position + Turned.GetColumn(2) * (-Forward * Speed) + Turned.GetColumn(0) * (Side * Speed);
    m_View.m_Position.m_Y += GetAxis(KeyCode::PageUp, KeyCode::PageDown) * Speed;

    if (Keys.IsPressed(KeyCode::Space) && GetModel() != nullptr)
    {
        PlayMotion(m_Motion + 1);
    }

    for (uint32_t Index = 0; Index <= kFinishedPicture; ++Index)
    {
        if (Keys.IsPressed(static_cast<KeyCode>(static_cast<uint32_t>(KeyCode::Digit0) + Index)))
        {
            m_Shown = Index;
        }
    }
}

tp::rs::SceneCamera LevelViewTask::MakeCamera(void) const
{
    static constexpr float kFieldOfView = 50.0f * kRadiansPerDegree;

    const StageSettings& Surroundings = StageEnvironmentManager::GetInstance().GetSettings();

    return { tp::K_MATH::Inverse(MakePlace(m_View)), kFieldOfView, Surroundings.m_NearClip, Surroundings.m_FarClip };
}

/** @brief Retail asks for the player's place and lets a script change the surroundings (LIB_SNOW_ENV_CB_ADD); here it is the camera's. */
void LevelViewTask::UpdateEnvironment(float DeltaSeconds)
{
    StageEnvironmentManager& Environment = StageEnvironmentManager::GetInstance();
    const EnvironmentArea* Area = EnvironmentAreas::GetInstance().Find(m_View.m_Position);
    const uint32_t Number = Area != nullptr ? Area->m_Pattern : EnvironmentAreas::kMapPattern;

    if (!Environment.IsAt(Number))
    {
        // Out of an area the way takes as long as it took into it. The camera starts where it is, without a way.
        m_BlendSeconds = Area != nullptr ? Area->m_BlendSeconds_maybe : m_BlendSeconds;
        const float Seconds = m_bIsPlaced ? m_BlendSeconds : 0.0f;

        if (Environment.ChangeTo(Number, Seconds))
        {
            capgras::Log("surroundings of area %u, within %.1f s", Number, Seconds);
        }
    }

    m_bIsPlaced = true;
    Environment.Update(DeltaSeconds);

    const StageSettings& Surroundings = Environment.GetSettings();
    const tp::gx::ExposureSettings Settings = MakeExposureSettings(Surroundings);

    const std::optional<float> Measured = m_Renderer.GetMeasuredEv();
    m_Exposure.SetSettings(Settings);
    m_Exposure.Update(Measured, DeltaSeconds);

    if (!m_bHasMeasured && Measured && Settings.m_bIsAutomatic)
    {
        m_bHasMeasured = true;
        capgras::Log("the picture asks for an exposure of %.2f; the stage allows %.2f to %.2f", *Measured, Settings.m_LeastEv,
                     Settings.m_GreatestEv);
    }

    tp::gx::PfxSettings& Effects = m_Renderer.GetPfxSettings();
    Effects.m_DisplayMap = Surroundings.m_DisplayMap;
    Effects.m_Gradient = Surroundings.m_Gradient;
    Effects.m_Bloom = Surroundings.m_Bloom;
    Effects.m_Measure = MakeLuminanceMeasure(Surroundings);
}

void LevelViewTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    CGameTask& Game = CGameTask::GetInstance();
    m_DeltaSeconds = Frame.m_DeltaSeconds;
    m_Seconds += Frame.m_DeltaSeconds;

    if (!m_bIsPrepared)
    {
        m_bIsPrepared = true;
        m_bHasFailed = !Prepare();

        if (!m_MapName.empty())
        {
            if (!m_ModelChoice.m_Player.empty())
            {
                snow::PlayableManager::GetInstance().Choose(m_ModelChoice.m_Player, 0);
            }

            Game.LoadMap(m_MapName.c_str(), m_ModelChoice.m_Entrance);
        }

        if (!m_ModelChoice.m_PackName.empty())
        {
            m_ModelPack = tp::fwk::ResourceManager::GetInstance().Load(m_ModelChoice.m_PackName.c_str());
        }
    }

    m_bHasFailed = m_bHasFailed || Game.HasFailed();

    if (m_bHasFailed)
    {
        return;
    }

    const bool IsLoading = (m_ModelPack && m_ModelPack->IsLoading()) || StageEnvironmentManager::GetInstance().IsLoading();

    if (!m_bIsCollected && (m_MapName.empty() || Game.IsMapRunning()) && !IsLoading)
    {
        if (!m_MapName.empty())
        {
            CollectMeshes();
            CollectLights();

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
        LookOverPlayer();
        m_bIsCollected = true;
    }

    MoveCamera(Frame.m_DeltaSeconds);

    if (m_bIsCollected && StageEnvironmentManager::GetInstance().HasStage())
    {
        UpdateEnvironment(Frame.m_DeltaSeconds);
    }

    Game.Update(Frame.m_DeltaSeconds);

    // Without a map the game stands still, but a character alone shall move.
    if (m_MapName.empty())
    {
        CGameTask::UpdateActors(Frame.m_DeltaSeconds);
    }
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
    std::vector<const tp::gx::SceneMesh*> Meshes;
    std::transform(m_Meshes.begin(), m_Meshes.end(), std::back_inserter(Meshes), [](const auto& Mesh) { return Mesh.get(); });

    const auto AddActor = [&Meshes](const CActor* pActor)
    {
        const auto* const pWithModel = dynamic_cast<const CActorModelBase*>(pActor);

        if (pWithModel != nullptr && pWithModel->GetMesh() != nullptr)
        {
            Meshes.push_back(pWithModel->GetMesh());
        }
    };

    CGameTask::GetInstance().Draw();
    AddActor(snow::PlayableManager::GetInstance().GetPlayer());

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        AddActor(Actor.get());
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);

    const StageEnvironmentManager& Environment = StageEnvironmentManager::GetInstance();
    const StageSettings& Surroundings = Environment.GetSettings();
    tp::rs::SceneLights Lights;
    Lights.m_Lamps = m_Lights;
    Lights.m_SpotLights = m_SpotLights;
    Lights.m_Sun = MakeSunLight(Surroundings);
    Lights.m_Ev = m_Ev.value_or(Environment.HasStage() ? m_Exposure.GetEv() : 0.0f);
    Lights.m_CharacterLight = Surroundings.m_CharacterLight;
    Lights.m_MeasuredEv = m_Exposure.GetMeasuredEv();

    if (m_Renderer.Record(List, Meshes, Lights, MakeCamera(), m_Seconds, m_DeltaSeconds, Window.m_Width, Window.m_Height))
    {
        if (m_Shown == kFinishedPicture)
        {
            m_Renderer.RecordOutput(List, Graphics.GetBackBufferTargets(), Window.m_Width, Window.m_Height);
        }
        else
        {
            RecordPicture(List, Window);
        }

        ++m_DrawnFrames;
    }

    Graphics.GetDevice().ExecuteCommandList(List);
}

/** @brief The render system is idle by now, so nothing recorded is still in use. */
bool LevelViewTask::OnFinalize(void)
{
    m_Meshes.clear();
    m_SpotLights.clear();
    ActorMan::GetInstance().DeleteAll();
    m_ModelPack.Reset();
    m_Renderer.Finalize();
    m_Lists = {};
    m_Pictures = {};
    m_Sampler.Reset();

    return true;
}
