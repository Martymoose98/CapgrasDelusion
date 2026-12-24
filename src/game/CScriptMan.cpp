#include "game/CScriptMan.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorRanges.h"
#include "game/AssetManager.h"
#include "game/CCamera.h"
#include "game/CGameTask.h"
#include "game/CPlayerParam.h"
#include "game/CSaveDataMan.h"
#include "game/Destinations.h"
#include "game/GameProgress.h"
#include "game/InputManager.h"
#include "game/LoadingScreen.h"
#include "game/PlayableManager.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"
#include "game/ScriptEffects.h"
#include "game/ScriptEventItem.h"
#include "game/ScriptPathScenes.h"
#include "game/ScriptScenes.h"
#include "game/ScriptShapes.h"
#include "game/ScriptWallLights.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gi/GiManager.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"

static constexpr const char* kLibraryName = "__lib__";
static constexpr const char* kGameName = GameScriptManager::kScript; // its table is there for all maps
static constexpr const char* kLoadFunction = "load";   // 0x140BA60C0
static constexpr const char* kStartFunction = "start"; // 0x140BA60C8

void PhaseScriptManager::Close(void) noexcept
{
    m_Machine.Close();
    m_Tables = {};
    m_Step = Step::Start;
    m_bIsRunning = false;
    m_bCallbacksDuringCalls = false;
}

void PhaseScriptManager::OpenTables(const char* pName, std::span<const uint8_t> Package)
{
    static constexpr const char* kEndings[Table_Count] = { ".settbll", "_CAMERA.settbll" };
    static constexpr size_t kLongestName = 31; // the packages cut their names there, and so does retail
    const tp::res::Kpk Parts(Package);

    for (int32_t Which = 0; Which < Table_Count; ++Which)
    {
        const std::string PartName = (std::string(pName) + kEndings[Which]).substr(0, kLongestName);
        m_Tables[Which] = ScriptTable(Parts.GetBytes(Parts.Find(PartName.c_str())));
    }
}

bool PhaseScriptManager::Open(const char* pName, std::span<const uint8_t> Package, std::span<const uint8_t> Library)
{
    Close();
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    Callbacks.Clear();

    const tp::res::Kpk Parts(Package);
    const int32_t Script = Parts.Find((std::string(pName) + ".lub").c_str());

    if (Script == tp::res::Kpk::kNotFound || !m_Machine.Open())
    {
        return false;
    }

    m_Machine.Register(GetCompanionCommands());
    m_Machine.Register(GetEventCommands());
    m_Machine.Register(GetFightCommands());
    m_Machine.Register(GetFlowCommands());
    m_Machine.Register(GetMapCommands());
    m_Machine.Register(GetMenuCommands());
    m_Machine.Register(GetPeopleCommands());
    m_Machine.Register(GetProgressCommands());
    m_Machine.Register(GetSavingCommands());
    m_Machine.Register(GetSoundCommands());
    m_Machine.Register(GetTalkCommands());
    m_Machine.Register(GetGaugeCommands());
    m_Machine.Register(GetShopCommands());
    m_Machine.Register(GetWorldCommands());
    m_Machine.Register(GetLookCommands());
    m_Machine.Register(GetStateCommands());
    m_Machine.Register(GetPlayerCommands());
    m_Machine.Register(GetCameraCommands()); // after the people: the player plays motions for scripts, too

    if (!m_Machine.RunChunk(Parts.GetBytes(Script), pName))
    {
        return false;
    }

    OpenTables(pName, Package);

    for (const ScriptTable& Table : m_Tables)
    {
        if (Table.IsValid())
        {
            Callbacks.AddTable(Table);
        }
    }

    // Behind the map's own, so a function of the library wins over one of the same name in the map.
    const tp::res::Kpk LibraryParts(Library);

    for (int32_t Index = 0; Index < LibraryParts.GetCount(); ++Index)
    {
        m_Machine.RunChunk(LibraryParts.GetBytes(Index), kLibraryName);
    }

    if (m_Machine.Begin(kLoadFunction))
    {
        while (m_Machine.Resume())
        {
            // Retail waits right here as well.
        }
    }

    return true;
}

/** @brief Goes on with `start`. False while it is not at its end, or when the script has to stop. */
bool PhaseScriptManager::ResumeStart(bool IsHeld)
{
    if (!m_bIsRunning)
    {
        m_Step = Step::Ended;
        return false;
    }

    if (IsHeld)
    {
        m_Step = Step::StartHeld;
        return false;
    }

    if (m_Machine.Resume())
    {
        m_Step = Step::StartRuns;
        return false;
    }

    m_Step = Step::Idle;

    return true;
}

/** @brief Goes on with a function that the script has asked for. */
void PhaseScriptManager::ResumeCall(bool IsHeld)
{
    if (m_bIsRunning && IsHeld)
    {
        m_Step = Step::CallHeld;
    }
    else if (m_bIsRunning && m_Machine.Resume())
    {
        m_Step = Step::CallRuns;
    }
    else
    {
        m_Step = Step::CallEnded;
    }
}

void PhaseScriptManager::BeginNext(const ScriptCallbacks::Frame& Now, bool IsHeld)
{
    const auto Next = m_bIsRunning ? ScriptCallbacks::GetInstance().TakeNext(Now.m_bTimersPaused) : std::nullopt;

    if (!Next)
    {
        m_Step = Step::Idle;
        return;
    }

    if (!m_Machine.Begin(Next->m_Function.c_str(), &Next->m_Arguments))
    {
        capgras::Log("the script has no function %s", Next->m_Function.c_str());
    }

    ResumeCall(IsHeld);
}

void PhaseScriptManager::Update(const ScriptCallbacks::Frame& Now, bool HasMapBegun, bool IsHeld)
{
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();

    switch (m_Step)
    {
    case Step::Start:
        Callbacks.ClearCallbacks();
        m_Step = Step::MapAwaited;

        [[fallthrough]];

    case Step::MapAwaited:
        // Retail then waits for the light between surfaces (0x140713180) and for the screen to be there (0x1400CCE10).
        if (!HasMapBegun)
        {
            return;
        }

        m_Machine.Begin(kStartFunction);

        [[fallthrough]];

    case Step::StartHeld:
    case Step::StartRuns:
        if (!ResumeStart(IsHeld))
        {
            return;
        }

        break;

    case Step::CallHeld:
        ResumeCall(IsHeld);
        return;

    case Step::CallRuns:
        if (m_bCallbacksDuringCalls)
        {
            Callbacks.Update(Now);
        }

        ResumeCall(IsHeld);

        return;

    case Step::CallEnded:
        // What has happened in one frame is all served, a call a frame, before anything new counts.
        if (m_bCallbacksDuringCalls)
        {
            Callbacks.Update(Now);
        }

        BeginNext(Now, IsHeld);

        return;

    case Step::Idle:
        break;

    case Step::Ended:
        return;
    }

    if (!m_bIsRunning)
    {
        m_Step = Step::Ended;
        return;
    }

    Callbacks.Update(Now);
    BeginNext(Now, IsHeld);
}

CScriptMan& CScriptMan::GetInstance(void)
{
    static CScriptMan s_Instance;

    return s_Instance;
}

std::string CScriptMan::FindName(const std::string& Typed)
{
    const std::string Path = "snow/script/" + Typed;
    std::string Name = Typed;

    if (tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives().Find(tp::fnd::HashTextPtr(Path.c_str())).m_pFile == nullptr)
    {
        std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(toupper(Letter)); });
    }

    return Name;
}

void CScriptMan::Load(const char* pName)
{
    Unload();
    m_Name = pName; // as it is, like retail: three names have small letters in them, and the archives tell the two apart
    m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, ("snow/script/" + m_Name).c_str());
}

bool CScriptMan::IsLoading(void) const noexcept
{
    return (m_Pack && m_Pack->IsLoading()) || (m_Library && m_Library->IsLoading()) || (m_GamePack && m_GamePack->IsLoading()) ||
           ScriptScenes::GetInstance().IsLoading() || ScriptActors::GetInstance().IsLoading();
}

std::span<const uint8_t> CScriptMan::GetPackage(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack, const std::string& Name) const
{
    const auto* const pFile = Pack && Pack->IsReady()
                                  ? dynamic_cast<const tp::res::ResFile*>(Pack->Find(tp::fnd::HashTextPtr((Name + ".pak").c_str())))
                                  : nullptr;

    return pFile != nullptr ? pFile->GetHeader() : std::span<const uint8_t>();
}

void CScriptMan::OpenTables(void)
{
    m_Phase.OpenTables(m_Name.c_str(), GetPackage(m_Pack, m_Name));
}

void CScriptMan::Begin(UpperScript& Top, const char* pScript, const char* pFunction)
{
    m_pTop = &Top;
    m_pTop->SetCall(pScript, pFunction);
    m_pTop->Load();
    m_NextPart = NextPart::None;
    m_WantedName.clear();
    m_bRunsPhases = true;
    m_bIsQuitWanted = false;
    m_bIsMapEnding = false;
    m_bHasFailed = false;
}

void CScriptMan::StartGame(NextPart First)
{
    Begin(m_Root, RootScriptManager::kScript, RootScriptManager::kFunction);
    m_NextPart = First;
}

void CScriptMan::StartPhase(const char* pName, int32_t Entrance)
{
    static constexpr int32_t kFirstEntrance = 1; // 0x140414AE0: also for 0 and less

    SetNextPhase(pName, std::max(Entrance, kFirstEntrance));
    m_Game.Reset();
    Begin(m_Game, GameScriptManager::kScript, GameScriptManager::kFunction);
}

void CScriptMan::SetPhase(const char* pName)
{
    m_WantedName = pName;
    CGameTask::GetInstance().ForgetMapEnd();
}

void CScriptMan::LoadPhase(void)
{
    Load(std::exchange(m_WantedName, {}).c_str());
    m_Library = AssetManager::GetInstance().Load(AssetManager::Owner::Script, (std::string("snow/script/") + kLibraryName).c_str());
    m_GamePack = AssetManager::GetInstance().Load(AssetManager::Owner::Always, (std::string("snow/script/") + kGameName).c_str());
    ScriptScenes::GetInstance().LoadFiles();
    m_bIsMapEnding = false;
}

bool CScriptMan::OpenPhase(void)
{
    const tp::res::Kpk GameParts(GetPackage(m_GamePack, kGameName));
    m_GameTable = ScriptTable(GameParts.GetBytes(GameParts.Find((std::string(kGameName) + ".settbll").c_str())));

    if (!m_Phase.Open(m_Name.c_str(), GetPackage(m_Pack, m_Name), GetPackage(m_Library, kLibraryName)))
    {
        capgras::Log("there is no script called %s", m_Name.c_str());
        m_bHasFailed = m_pTop == &m_Game; // the title is above, else
        return false;
    }

    m_Phase.Start();
    capgras::Log("the script of %s, entrance %d", m_Name.c_str(), GetEntrance());

    // One script names no map at all and only shows a film. Retail keeps the name of the last map (inferred); ours goes on without a level.
    if (CGameTask& Game = CGameTask::GetInstance(); Game.IsWithoutMap())
    {
        Game.LoadMap("", GetEntrance());
    }

    return true;
}

void CScriptMan::EndPhase(CGameTask::MapEnd Why) noexcept
{
    m_Phase.RequestEnd();

    if (!CGameTask::GetInstance().IsWithoutMap())
    {
        m_bIsMapEnding = true;
        CGameTask::GetInstance().RequestMapEnd(Why);
    }
}

void CScriptMan::SetNextPhase(const char* pName, int32_t Entrance) noexcept
{
    GameSaveData& Data = GameProgress::GetInstance().GetData();
    strncpy_s(Data.m_Phase, pName, _TRUNCATE);
    Data.m_Entrance = Entrance;
}

int32_t CScriptMan::GetEntrance(void) const noexcept
{
    return GameProgress::GetInstance().GetData().m_Entrance;
}

void CScriptMan::ChangeMap(const char* pName, int32_t Entrance)
{
    SetNextPhase(pName, Entrance);
    EndPhase(CGameTask::MapEnd::NextMap);
}

void CScriptMan::RestartPhase(bool IsQuick)
{
    EndPhase(IsQuick ? CGameTask::MapEnd::QuickRestart : CGameTask::MapEnd::Restart);
}

/** @brief 0x1406BFCD0, 0x1406BFDB0, 0x1406BFC70 and 0x1406712B0 (read). */
static ScriptCallbacks::Walk GetWalk(const snow::ActorPlayable& Player) noexcept
{
    using Walk = ScriptCallbacks::Walk;

    switch (Player.GetController().m_Mode)
    {
    case snow::MoveMode::Stand:
        return Player.IsJustMoving() ? Walk::Stands : Walk::Other;
    case snow::MoveMode::Walk:
        return Player.IsJustMoving() ? Walk::Walks : Walk::Other;
    case snow::MoveMode::Run:
        return Player.IsJustMoving() ? Walk::Runs : Walk::Other;
    case snow::MoveMode::Dash:
        return Walk::Dashes;
    default:
        return Walk::Other;
    }
}

void CScriptMan::LookAtPlayer(float DeltaSeconds)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool HadPlayer = m_Frame.m_bHasPlayer;

    m_Frame.m_DeltaSeconds = DeltaSeconds;
    m_Frame.m_bTimersPaused = (m_Pause & (Pause_Scripts | Pause_Timers)) != 0;
    m_Frame.m_bHasPlayer = pPlayer != nullptr;

    if (pPlayer != nullptr)
    {
        const tp::K_MATH::CVector Position = pPlayer->GetPosition();
        m_Frame.m_PlayerBefore = HadPlayer ? m_Frame.m_Player : Position;
        m_Frame.m_Player = Position;
        m_Frame.m_PlayerWalk = GetWalk(*pPlayer);
        m_Frame.m_PlayerLifeShare = static_cast<float>(CPlayerParam::GetPlayed().GetLife()) /
                                    static_cast<float>(std::max(CPlayerParam::GetPlayed().GetMaxLife(), 1));
    }

    const MenuInput& Buttons = InputManager::GetInstance().GetMenuInput();
    m_Frame.m_CameraBefore = m_Frame.m_Camera;
    m_Frame.m_Camera = CameraManager::GetInstance().GetState().m_View.GetColumn(tp::K_MATH::kTranslationColumn);
    m_Frame.m_bHasAnyButton = InputManager::GetInstance().GetSkipInput().m_bHasAny;
    m_Frame.m_Decide = static_cast<uint8_t>(Buttons.m_PadDecide | Buttons.m_KeyDecide);
    m_Frame.m_Cancel = static_cast<uint8_t>(Buttons.m_PadCancel | Buttons.m_KeyCancel);
}

/**
 * @brief Whether the map may begin: it is there, its light has come so far that it can be seen, and the loading screen has gone. In
 * 0x140415710 (read), before `start`; retail waits for the shadows of the map as well, which come with the meshes here.
 */
bool CScriptMan::IsMapShown(void)
{
    if (!CGameTask::GetInstance().IsMapRunning())
    {
        return false;
    }

    if (m_Phase.GetStep() > PhaseScriptManager::Step::MapAwaited)
    {
        return true;
    }

    if (!tp::gi::GiManager::GetInstance().GetRuntime().IsReadyToShow())
    {
        return false;
    }

    LoadingScreen::GetInstance().Hide();

    return !LoadingScreen::GetInstance().IsVisible();
}

void CScriptMan::UpdatePhase(void)
{
    if (!m_Phase.IsOpen())
    {
        return;
    }

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    ActionTargets::GetInstance().Update(pPlayer != nullptr ? &pPlayer->GetMatrix() : nullptr,
                                        pPlayer != nullptr ? pPlayer->GetRadius() : 0.0f, GetPause() != 0);
    ScriptEventItem::GetInstance().Update();
    m_Phase.Update(m_Frame, IsMapShown(), (GetPause() & Pause_Scripts) != 0);
}

void CScriptMan::Update(float DeltaSeconds)
{
    if (!m_bRunsPhases || m_bHasFailed || m_pTop->IsLoading())
    {
        return;
    }

    ScreenFade::GetInstance().Update(DeltaSeconds);
    CSaveDataMan::GetInstance().Update(DeltaSeconds);
    ScreenFade::GetSceneInstance().Update(DeltaSeconds);
    LookAtPlayer(DeltaSeconds);

    if (m_GlobalSeconds)
    {
        *m_GlobalSeconds += DeltaSeconds;
    }

    if (m_pTop->IsWanted())
    {
        if (!m_pTop->Open())
        {
            m_bHasFailed = true;
            return;
        }

        m_pTop->Start();
    }

    if (m_pTop == &m_Root)
    {
        m_Root.Update();
    }
    else
    {
        m_Game.Update();
    }
}

void CScriptMan::Unload(void) noexcept
{
    ScriptScenes::GetInstance().Clear();
    ScriptPathScenes::GetInstance().Clear();
    ScriptShapes::GetInstance().Clear();
    ScriptWallLights::GetInstance().Clear();
    ScriptEffects::GetInstance().Clear();
    ScriptActors::GetInstance().Clear();
    ScriptEventItem::GetInstance().Clear();
    m_Phase.Close();
    ScriptCallbacks::GetInstance().Clear();
    Destinations::GetInstance().Clear();
    ActorRanges::GetInstance().Clear();
    m_Pack.Reset();
    m_Library.Reset();
}

void CScriptMan::Finalize(void) noexcept
{
    Unload();
    m_GameTable = {};
    m_GamePack.Reset();
    m_Game.Close();
    m_Root.Close();
    ScriptScenes::GetInstance().Finalize();
}

bool CScriptMan::FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept
{
    return m_Phase.GetTable(Table_Map).FindPoint(Number, Point) || m_Phase.GetTable(Table_Camera).FindPoint(Number, Point);
}
