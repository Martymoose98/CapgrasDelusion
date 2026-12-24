#include "game/CompanionMan.h"
#include "game/CrisisPicture.h"
#include "game/CurveManager.h"
#include "game/GameApplication.h"

#include <algorithm>
#include <limits>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/AppDecalManager.h"
#include "game/AppSceneEnvironmentManager.h"
#include "game/AssetManager.h"
#include "game/BgManager.h"
#include "game/BulletMan.h"
#include "game/CMovieMan.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/CameraShaker.h"
#include "game/FlagPoints.h"
#include "game/FootStepPrinter.h"
#include "game/GameDifficult.h"
#include "game/GameProgress.h"
#include "game/GroundMaterials.h"
#include "game/CameraDither.h"
#include "game/DropItems.h"
#include "game/EnemySpec.h"
#include "game/HitBlood.h"
#include "game/InputManager.h"
#include "game/MapPaths.h"
#include "game/PadShakes.h"
#include "game/PhysicsBoneManager.h"
#include "game/PartnerSwitch.h"
#include "game/PlayableManager.h"
#include "game/ResCJFS.h"
#include "game/ResCTFL.h"
#include "game/ResKpk.h"
#include "game/ResLevel.h"
#include "game/SceneBoot.h"
#include "game/StageEnvironmentManager.h"
#include "game/TaskSound.h"
#include "game/WeaponMan.h"
#include "game/WindAreaSettingMan.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/fwk/Scene.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::GameLoopTask;
using tp::fwk::GameLoopTaskManager;
using tp::fwk::MainSceneController;
using tp::fwk::ResourceManager;
using tp::fwk::Win32::LaunchParams;
using tp::gx::GxCentral;
using tp::gx::GxRenderSystem;

// The priorities of 0x14007C710.
static constexpr int32_t kResourcePriority = 119;
static constexpr int32_t kSoundPriority = 120;
static constexpr int32_t kSceneControllerPriority = 116;

GameApplication* GameApplication::s_pInstance = nullptr;

static constexpr int64_t kFinalizeTimeoutMs = 60000; // 0x140068DC0
static constexpr uint32_t kBackBufferFormat = 28;    // tp::rhi's number for R8G8B8A8_UNORM; which one retail asks for is not read

bool GameApplication::OnInitialize(LaunchParams& Params)
{
    capgras::NotBuilt(0x140075060, "Steam: SteamAPI_RestartAppIfNecessary and SteamAPI_Init");
    ResourceManager::GetInstance().SetDataFolders((m_GameFolder + "data/").c_str(), "../build_assets/rom/pc/");

    Params.m_Monitor = -1;
    Params.m_WindowWidth = kDefaultWidth;
    Params.m_WindowHeight = kDefaultHeight;
    Params.m_RenderWidth_maybe = kDefaultWidth;
    Params.m_RenderHeight_maybe = kDefaultHeight;
    Params.m_Title = L"NieR Replicant ver.1.22474487139...";

    return true;
}

bool GameApplication::OnWindowCreated(const LaunchParams& Params)
{
    if (!InitializeSystems(Params))
    {
        return false;
    }

    capgras::NotBuilt(0x140069BA0, "the window message hooks of Dear ImGui and the system IME (0x140069E20)");
    AddFirstTasks();

    GameLoopTaskManager& Tasks = GameLoopTaskManager::GetInstance();

    while (!m_bBootFinished)
    {
        Tasks.SystemUpdate();
        Tasks.RunOnBeginFrame(m_Frame);
        Tasks.RunOnPreUpdate(m_Frame);
        Tasks.RunOnUpdate(m_Frame);
        Tasks.RunOnPostUpdate(m_Frame);
        Tasks.RunOnDrawUpdate(m_Frame);
        Tasks.RunOnEndFrame(m_Frame);
    }

    return true;
}

/** @brief 0x14007C710 (read). */
void GameApplication::AddFirstTasks(void)
{
    GameLoopTaskManager& Tasks = GameLoopTaskManager::GetInstance();
    s_pInstance = this;


    CMovieMan::GetInstance().SetGameFolder(m_GameFolder);

    if (m_bHasSound)
    {
        TaskSound::GetInstance().SetGameFolder(m_GameFolder);
        Tasks.Add(TaskSound::GetInstance(), kSoundPriority, true);
    }

    Tasks.Add(m_TaskResource, kResourcePriority, true);

    MainSceneController& Scenes = MainSceneController::GetInstance();
    Tasks.Add(Scenes, kSceneControllerPriority, true, GameLoopTask::Group::Game);
    Scenes.SetNextScene(&SceneBoot::Create);
}

void GameApplication::OnBootFinished(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Resident)
{
    s_pInstance->SetBootFinished();

    capgras::NotBuilt(0x14007FD60, "SystemTask (priority 123)");
    capgras::NotBuilt(0x140080110, "TaskAppRender (122): the renderer");
    capgras::NotBuilt(0x140082250, "UIDrawTask (121)");
    GameLoopTaskManager::GetInstance().Add(s_pInstance->m_ActorTask, ActorTask::kPriority, true, GameLoopTask::Group::Game);
    capgras::NotBuilt(0x140082400, "UIUpdateTask (102)");

    s_pInstance->AddRenderTask(Resident);
}

/**
 * @brief The graphics and resource parts of 0x140068030. The decompiler fails on that function, so only its calls are read.
 */
bool GameApplication::InitializeSystems(const LaunchParams& Params)
{
    capgras::NotBuilt(0x140068030, "memory, jobs, input, users, sound, fonts and the Cavia layer (0x140406150)");

    tp::gx::GxRenderSystemDesc Desc;
    Desc.m_Swapchain.m_Width = static_cast<uint32_t>(m_ClientWidth);
    Desc.m_Swapchain.m_Height = static_cast<uint32_t>(m_ClientHeight);
    Desc.m_Swapchain.m_Format = static_cast<tp::rhi::Format>(kBackBufferFormat);
    Desc.m_Swapchain.m_BufferCount = static_cast<uint32_t>(Params.m_BackBufferCount_maybe);
    Desc.m_Swapchain.m_hWindow = GetWindow();
    Desc.m_bDebugLayer = m_bDebugLayer;

    if (!GxRenderSystem::GetInstance().Initialize(Desc))
    {
        return false;
    }

    GxCentral::GetInstance().Initialize(GxRenderSystem::GetInstance().GetDevice());

    // 0x14007CA60
    ResourceManager& Resources = ResourceManager::GetInstance();
    Resources.RegisterKind("blvl", &ResLevel::Create);
    Resources.RegisterKind("cgol", &ResCGOL::Create);
    Resources.RegisterKind("mdvl", &ResMDVL::Create);
    Resources.RegisterKind("cmpl", &ResCMPL::Create);
    Resources.RegisterKind("cjfs", &ResCJFS::Create);
    Resources.RegisterKind("pakl", &ResPAKL::Create);
    Resources.RegisterKind("ctf", &ResCTFL::Create);
    Resources.RegisterKind("ctfl", &ResCTFL::Create);

    return Resources.Initialize();
}

void GameApplication::GameMain(void)
{
    while (IsRunning())
    {
        RunFrame();
    }

    capgras::NotBuilt(0x140405E60, "the end of the Cavia layer");

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    Graphics.ExecuteCommand();
    Graphics.WaitIdle();
}

void GameApplication::UpdateInput(float DeltaSeconds)
{
    InputManager::GetInstance().Update(DeltaSeconds);
}

/**
 * @brief 0x140069200 (read). The GPU works on the last frame's lists while the tasks make the next ones.
 *
 * A frame that took longer than a thirtieth of a second counts as one, so whoever falls while something is loaded does not go through the
 * floor. Ours on purpose: retail also counts a frame as a sixtieth when it was shorter, and so the game runs too fast on a screen of more
 * than 60 Hz. Here it goes by the time that has passed.
 */
bool GameApplication::s_bIsRealTime = false;

void GameApplication::RunFrame(void)
{
    static constexpr float kLongestUsual = 1.0f / 30.0f; // seconds, 0x140D4F038
    const float kLongestFrame = s_bIsRealTime ? std::numeric_limits<float>::max() : kLongestUsual;

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    Graphics.ExecuteCommand();

    // Present waits for the vertical blank and so sets the pace.
    LARGE_INTEGER Now;
    LARGE_INTEGER Frequency;
    QueryPerformanceCounter(&Now);
    QueryPerformanceFrequency(&Frequency);

    const int64_t Elapsed = m_LastTime != 0 ? Now.QuadPart - m_LastTime : 0;
    m_Frame.m_DeltaSeconds = std::min(static_cast<float>(Elapsed) / static_cast<float>(Frequency.QuadPart), kLongestFrame);
    m_LastTime = Now.QuadPart;

    if (!m_FrameTimes.empty())
    {
        m_Frame.m_DeltaSeconds = std::min(m_FrameTimes[m_FrameTimesUsed++ % m_FrameTimes.size()], kLongestFrame);
    }

    GameLoopTaskManager& Tasks = GameLoopTaskManager::GetInstance();
    Tasks.SystemUpdate();
    Tasks.RunOnBeginFrame(m_Frame);
    Tasks.RunOnPreUpdate(m_Frame);
    capgras::NotBuilt(0x140406210, "RunFrame_LegacyPreUpdate: the Cavia clock and sound");
    GameProgress::GetInstance().GetData().m_PlaySeconds += m_Frame.m_DeltaSeconds; // also in menus: a new game begins at 0
    UpdateInput(m_Frame.m_DeltaSeconds);
    ShakePad(m_Frame.m_DeltaSeconds);
    Tasks.RunOnUpdate(m_Frame);
    Tasks.RunOnPostUpdate(m_Frame);
    Tasks.RunOnDrawUpdate(m_Frame);
    capgras::NotBuilt(0x140405A80, "RunFrame_LegacyPostDraw");
    Tasks.RunOnEndFrame(m_Frame);

    Graphics.WaitIdle();
    OnFrameRendered();

    // Retail sleeps here for what is left of the frame, at most 16 ms.
    if (!Graphics.Present())
    {
        capgras::NotBuilt(0x1407D4380, "leaving full screen when the window cannot show a picture");
        ShowWindow(GetWindow(), SW_FORCEMINIMIZE);
    }

    Graphics.ReadyToNextFrame();
    ++m_Frame.m_Index;
}

/** @brief Only the pad that the player has in the hand. */
void GameApplication::ShakePad(float DeltaSeconds)
{
    const InputManager& Input = InputManager::GetInstance();
    const bool IsHeld = (CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_World) != 0;

    snow::PadShakes::GetInstance().Update(IsHeld ? 0.0f : DeltaSeconds, !IsHeld && Input.IsPadInUse() && Input.IsWindowActive());
}

void GameApplication::OnFinalize(void)
{
    if (!GameLoopTaskManager::GetInstance().Finalize(kFinalizeTimeoutMs))
    {
        capgras::Log("a task did not end in time");
    }

    snow::PartnerSwitch::GetInstance().Finalize(); // before the next two: it gives them back what is theirs
    CompanionMan::GetInstance().Finalize();
    snow::PlayableManager::GetInstance().Finalize();
    snow::GameDifficult::GetInstance().Finalize();
    WeaponMan::GetInstance().Finalize();
    BulletMan::GetInstance().Finalize();
    FlagPoints::GetInstance().Finalize();
    CSnowCamera::GetInstance().Finalize();
    snow::HitBlood::GetInstance().Finalize();
    DropItems::GetInstance().Finalize();
    snow::CameraDitherFile::GetInstance().Finalize();
    snow::EnemySpecs::GetInstance().Finalize();
    AppDecalManager::GetInstance().Finalize();
    snow::FootStepPrinter::GetInstance().Finalize();
    snow::ModelRimFlashFile::GetInstance().Finalize();
    snow::CurveManager::GetInstance().Finalize();
    snow::CrisisPicture::GetInstance().Finalize();
    camera_shaker::GetInstance().Finalize();
    snow::PadShakes::GetInstance().Finalize();
    snow::GroundMaterials::GetInstance().Finalize();
    MapPaths::GetInstance().Finalize();
    CScriptMan::GetInstance().Finalize();
    ActorMan::GetInstance().DeleteAll();
    ActorMan::GetInstance().GetMovement().Finalize();
    CScriptMan::GetInstance().Unload();
    BgManager::GetInstance().Finalize();
    AppSceneEnvironmentManager::GetInstance().Finalize();
    StageEnvironmentManager::GetInstance().Finalize();
    snow::WindAreaSettingMan::GetInstance().Finalize();
    snow::app_physics_bone_manager::GetInstance().Finalize();
    AssetManager::GetInstance().Finalize();
    ResourceManager::GetInstance().Finalize();
    GxCentral::GetInstance().Finalize();
    GxRenderSystem::GetInstance().Finalize();
}
