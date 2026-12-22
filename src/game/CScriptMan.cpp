#include "game/CScriptMan.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/AssetManager.h"
#include "game/CGameTask.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"
#include "game/ScriptScenes.h"
#include "game/ScriptShapes.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"

static constexpr const char* kLibraryName = "__lib__";
static constexpr const char* kGameName = "__game__";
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

    m_Machine.Register(GetFlowCommands());
    m_Machine.Register(GetPeopleCommands());
    m_Machine.Register(GetProgressCommands());
    m_Machine.Register(GetSoundCommands());
    m_Machine.Register(GetWorldCommands());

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

void CScriptMan::Load(const char* pName)
{
    Unload();
    m_Name = pName;
    std::transform(m_Name.begin(), m_Name.end(), m_Name.begin(), [](unsigned char Letter) { return static_cast<char>(toupper(Letter)); });
    m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, ("snow/script/" + m_Name).c_str());
}

bool CScriptMan::IsLoading(void) const noexcept
{
    return (m_Pack && m_Pack->IsLoading()) || (m_Library && m_Library->IsLoading()) || (m_Game && m_Game->IsLoading()) ||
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

void CScriptMan::StartPhase(const char* pName, int32_t Entrance)
{
    static constexpr int32_t kFirstEntrance = 1; // 0x140414AE0: also for 0 and less

    Load(pName);
    m_Library = AssetManager::GetInstance().Load(AssetManager::Owner::Script, (std::string("snow/script/") + kLibraryName).c_str());
    m_Game = AssetManager::GetInstance().Load(AssetManager::Owner::Always, (std::string("snow/script/") + kGameName).c_str());
    ScriptScenes::GetInstance().LoadFiles();
    m_NextName.clear();
    SetNextPhase(m_Name.c_str(), std::max(Entrance, kFirstEntrance));
    m_bRunsPhases = true;
    m_bHasFailed = false;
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
    m_Phase.RequestEnd();
    SetNextPhase(pName, Entrance);
    m_NextName = GameProgress::GetInstance().GetData().m_Phase;
    CGameTask::GetInstance().RequestMapEnd();
}

void CScriptMan::RestartPhase(void)
{
    m_Phase.RequestEnd();
    m_NextName = m_Name;
    CGameTask::GetInstance().RequestMapEnd();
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
    }
}

void CScriptMan::Update(float DeltaSeconds)
{
    if (!m_bRunsPhases || m_bHasFailed || IsLoading())
    {
        return;
    }

    if (!m_NextName.empty())
    {
        // The old map has gone when nothing of it is left.
        if (CGameTask::GetInstance().GetMapName()[0] == '\0')
        {
            StartPhase(std::exchange(m_NextName, {}).c_str(), GetEntrance());
        }

        return;
    }

    ScreenFade::GetInstance().Update(DeltaSeconds);
    LookAtPlayer(DeltaSeconds);

    if (!m_Phase.IsOpen())
    {
        const tp::res::Kpk GameParts(GetPackage(m_Game, kGameName));
        m_GameTable = ScriptTable(GameParts.GetBytes(GameParts.Find((std::string(kGameName) + ".settbll").c_str())));

        if (!m_Phase.Open(m_Name.c_str(), GetPackage(m_Pack, m_Name), GetPackage(m_Library, kLibraryName)))
        {
            capgras::Log("there is no script called %s", m_Name.c_str());
            m_bHasFailed = true;
            return;
        }

        m_Phase.Start();
    }

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    ActionTargets::GetInstance().Update(pPlayer != nullptr ? &pPlayer->GetMatrix() : nullptr,
                                        pPlayer != nullptr ? pPlayer->GetRadius() : 0.0f, m_Pause != 0);
    m_Phase.Update(m_Frame, CGameTask::GetInstance().IsMapRunning(), (m_Pause & Pause_Scripts) != 0);
}

void CScriptMan::Unload(void) noexcept
{
    ScriptScenes::GetInstance().Clear();
    ScriptShapes::GetInstance().Clear();
    ScriptActors::GetInstance().Clear();
    m_Phase.Close();
    ScriptCallbacks::GetInstance().Clear();
    m_Pack.Reset();
    m_Library.Reset();
}

void CScriptMan::Finalize(void) noexcept
{
    Unload();
    m_GameTable = {};
    m_Game.Reset();
    ScriptScenes::GetInstance().Finalize();
}

bool CScriptMan::FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept
{
    return m_Phase.GetTable(Table_Map).FindPoint(Number, Point) || m_Phase.GetTable(Table_Camera).FindPoint(Number, Point);
}
