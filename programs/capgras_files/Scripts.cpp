#include "Scripts.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/ActionTargets.h"
#include "game/CEventMan.h"
#include "game/CScriptMan.h"
#include "game/GameProgress.h"
#include "game/ScreenFade.h"
#include "libtp/res/ResourcePack.h"

static constexpr const char* kFolder = "snow/script/";
static constexpr const char* kLibraryName = "__lib__";
static constexpr const char* kSharedMark = "__"; // the scripts that belong to no map start with it

/** @brief What all scripts together asked of a command. */
struct CommandTotal
{
    uint32_t m_Calls = 0;
    uint32_t m_Scripts = 0;
    bool m_bIsBuilt = false;
};

using CommandTotals = std::map<std::string, CommandTotal, std::less<>>;

/** @brief The commands that some script calls up to the end of its `start`. */
static std::set<std::string, std::less<>> s_SetUpCommands;
static bool s_bPrintsCalls = false;

/** @brief The last map that a script has asked for, with the point where one comes in. */
static std::string s_NextMap;

/** @brief The .pak out of a script's PACK, copied; empty if it is not there. */
static std::vector<uint8_t> ReadPackage(const Game& Installed, const std::string& Name)
{
    const Game::FoundFile Found = Installed.Find((kFolder + Name).c_str());
    std::vector<uint8_t> Unpacked;
    std::string Error;

    if (Found.m_pFile == nullptr || !Found.m_pArchive->ReadFile(*Found.m_pFile, Unpacked, Error))
    {
        fprintf(stderr, "%s: %s\n", Name.c_str(), Error.empty() ? "is not there" : Error.c_str());
        return {};
    }

    tp::res::ResourcePack Pack{ tp::fnd::HashTextPtr(Name.c_str()) };

    if (!Pack.Load(std::move(Unpacked), Error))
    {
        fprintf(stderr, "%s: %s\n", Name.c_str(), Error.c_str());
        return {};
    }

    for (const tp::res::PackHeader::File& File : Pack.GetFiles())
    {
        if (Name + ".pak" == File.m_Name.m_Text.Get())
        {
            return { File.m_Document.Get(), File.m_Document.Get() + File.m_DocumentSize };
        }
    }

    return {};
}

static std::vector<std::string> FindScripts(const Game& Installed)
{
    std::vector<std::string> Names;

    for (const Game::Part& Part : Installed.m_Parts)
    {
        for (uint32_t Index = 0; Index < Part.m_pArchive->GetFileCount(); ++Index)
        {
            const char* const pName = Part.m_pArchive->GetFile(Index).m_Name.m_Text.Get();

            if (strncmp(pName, kFolder, strlen(kFolder)) == 0 && strncmp(pName + strlen(kFolder), kSharedMark, strlen(kSharedMark)) != 0)
            {
                Names.emplace_back(pName + strlen(kFolder));
            }
        }
    }

    std::sort(Names.begin(), Names.end());
    Names.erase(std::unique(Names.begin(), Names.end()), Names.end());

    return Names;
}

static constexpr int32_t kEntrance = 1;
static constexpr int32_t kFramesPerSecond = 30;

/** @brief A map's script without its map, with somebody who stands where one puts them. */
class ScriptStage
{
public:
    ScriptStage(const std::string& Name, const std::vector<uint8_t>& Package, const std::vector<uint8_t>& Library)
        : m_Name(Name), m_Package(Package), m_Library(Library)
    {}

    ~ScriptStage(void) { Close(); }

    ScriptStage(const ScriptStage&) = delete;
    ScriptStage& operator=(const ScriptStage&) = delete;

    /** @brief From a new game to the end of `load`. */
    bool Open(void)
    {
        GameProgress::GetInstance().StartNewGame();
        ScreenFade::GetInstance() = {};
        CEventMan::GetInstance().SetOff(); // nobody here loads a scene, and the scripts would wait for it
        m_Scripts.SetNextPhase(m_Name.c_str(), kEntrance);
        m_Scripts.SetPause(0);
        m_Frame = {};
        m_Frame.m_DeltaSeconds = 1.0f / kFramesPerSecond;
        m_Scripts.SetFrame(m_Frame);

        if (!m_Phase.Open(m_Name.c_str(), m_Package, m_Library))
        {
            return false;
        }

        tp::K_MATH::CMatrix Place;

        if (m_Scripts.FindPoint(kEntrance, Place))
        {
            MovePlayer(Place.GetColumn(tp::K_MATH::kTranslationColumn));
        }

        m_Phase.Start();

        return true;
    }

    /** @brief Runs `start`. @return after how many frames it has ended, or nothing if it has not in a minute. */
    std::optional<int32_t> RunStart(void)
    {
        static constexpr int32_t kLongestStart = 60 * kFramesPerSecond;

        for (int32_t Index = 1; Index <= kLongestStart; ++Index)
        {
            Step();

            if (m_Phase.GetStep() > PhaseScriptManager::Step::StartRuns)
            {
                return Index;
            }
        }

        return {};
    }

    void Step(void)
    {
        const uint32_t Pause = m_Scripts.GetPause();
        m_Frame.m_bTimersPaused = (Pause & (CScriptMan::Pause_Scripts | CScriptMan::Pause_Timers)) != 0;
        m_Scripts.SetFrame(m_Frame);
        ScreenFade::GetInstance().Update(m_Frame.m_DeltaSeconds);
        m_Phase.Update(m_Frame, true, (Pause & CScriptMan::Pause_Scripts) != 0);
        m_Frame.m_PlayerBefore = m_Frame.m_Player;
    }

    void MovePlayer(const tp::K_MATH::CVector& Position)
    {
        m_Frame.m_PlayerBefore = m_Frame.m_bHasPlayer ? m_Frame.m_Player : Position;
        m_Frame.m_Player = Position;
        m_Frame.m_bHasPlayer = true;
    }

    bool HasEnded(void) const { return m_Phase.HasEnded(); }
    const ScriptManager& GetMachine(void) const { return m_Phase.GetMachine(); }

    /** @brief The places that both tables have. */
    std::vector<ScriptArea> GetAreas(void) const
    {
        std::vector<ScriptArea> Areas;

        for (const auto Which : { CScriptMan::Table_Map, CScriptMan::Table_Camera })
        {
            const auto Some = m_Scripts.GetTable(Which).GetAreas();
            Areas.insert(Areas.end(), Some.begin(), Some.end());
        }

        return Areas;
    }

    void Close(void)
    {
        m_Phase.Close();
        ScriptCallbacks::GetInstance().Clear();
    }

private:
    CScriptMan& m_Scripts = CScriptMan::GetInstance();
    PhaseScriptManager& m_Phase = m_Scripts.GetPhase();
    ScriptCallbacks::Frame m_Frame;
    const std::string& m_Name;
    const std::vector<uint8_t>& m_Package;
    const std::vector<uint8_t>& m_Library;
};

/** @brief Runs one script and adds what it asked for to the totals. */
static bool RunScript(const Game& Installed, const std::string& Name, const std::vector<uint8_t>& Library, CommandTotals& Totals)
{
    static constexpr int32_t kFramesAfterStart = 10 * kFramesPerSecond;

    const std::vector<uint8_t> Package = ReadPackage(Installed, Name);
    ScriptStage Stage(Name, Package, Library);

    if (!Stage.Open())
    {
        printf("%-28s could not be loaded\n", Name.c_str());
        return false;
    }

    const std::optional<int32_t> StartFrames = Stage.RunStart();

    for (int32_t Index = 0; Index < kFramesAfterStart && StartFrames && !Stage.HasEnded(); ++Index)
    {
        Stage.Step();
    }

    size_t Missing = 0;
    size_t Built = 0;

    for (const auto& [Command, Usage] : Stage.GetMachine().GetUsage())
    {
        CommandTotal& Total = Totals[Command];
        Total.m_Calls += Usage.m_Calls;
        Total.m_bIsBuilt = Usage.m_bIsBuilt;
        ++Total.m_Scripts;
        (Usage.m_bIsBuilt ? Built : Missing) += 1;
    }

    printf("%-28s start %s after %4d frames; commands: %3zu built, %3zu not; waits for %3zu things, %4zu places\n", Name.c_str(),
           StartFrames ? "ended" : "still runs", StartFrames.value_or(0), Built, Missing, ScriptCallbacks::GetInstance().GetCount(),
           Stage.GetAreas().size());

    return true;
}

/**
 * @brief Finds the ways out of a map: goes to each of its places in turn, always in a new game, and waits whether the script asks for
 * another map.
 */
static size_t WalkScript(const Game& Installed, const std::string& Name, const std::vector<uint8_t>& Library)
{
    static constexpr int32_t kWaitFrames = 20 * kFramesPerSecond;
    static constexpr float kStepAside = 0.5f; // metres, to go through a gate
    static constexpr tp::K_MATH::CVector kSides[] = { { kStepAside, 0.0f, kStepAside }, { -kStepAside, 0.0f, -kStepAside } };

    const std::vector<uint8_t> Package = ReadPackage(Installed, Name);
    ScriptStage Stage(Name, Package, Library);

    if (!Stage.Open())
    {
        return 0;
    }

    const std::vector<ScriptArea> Areas = Stage.GetAreas();
    std::set<std::string> Ways;

    for (const ScriptArea& Area : Areas)
    {
        const bool IsGate = Area.GetShape() == ScriptArea::Shape::Line;
        const tp::K_MATH::CVector End = { Area.m_Unknown0C, Area.m_HalfWidth, Area.m_HalfHeight };
        const tp::K_MATH::CVector Middle = IsGate ? (Area.m_Center + End) * 0.5f : Area.m_Center;

        if (!Stage.Open() || !Stage.RunStart())
        {
            break;
        }

        s_NextMap.clear();

        if (IsGate)
        {
            Stage.MovePlayer(Middle + kSides[0]);
            Stage.Step();
            Stage.MovePlayer(Middle + kSides[1]);
        }
        else
        {
            Stage.MovePlayer(Middle);
        }

        for (int32_t Index = 0; Index < kWaitFrames && !Stage.HasEnded(); ++Index)
        {
            Stage.Step();
        }

        if (!s_NextMap.empty())
        {
            Ways.insert("place " + std::to_string(Area.m_Number) + " -> " + s_NextMap);
        }
    }

    // The same for everything that can be used there.
    for (size_t Index = 0; Stage.Open() && Stage.RunStart() && Index < ActionTargets::GetInstance().GetTargets().size(); ++Index)
    {
        const int32_t Id = ActionTargets::GetInstance().GetTargets()[Index].m_Id;
        s_NextMap.clear();
        ScriptCallbacks::GetInstance().AnnounceUse(Id);

        for (int32_t Frame = 0; Frame < kWaitFrames && !Stage.HasEnded(); ++Frame)
        {
            Stage.Step();
        }

        if (!s_NextMap.empty())
        {
            Ways.insert("use " + std::to_string(Id) + " -> " + s_NextMap);
        }
    }

    for (const std::string& Way : Ways)
    {
        printf("%-28s %s\n", Name.c_str(), Way.c_str());
    }

    return Ways.size();
}

/** @brief Sees every command before it runs. Its line has its name and its arguments, texts in quotes. */
static void NoteCall(const char* pName, ScriptCall& Call)
{
    if (CScriptMan::GetInstance().GetPhase().GetStep() <= PhaseScriptManager::Step::StartRuns)
    {
        s_SetUpCommands.insert(pName);
    }

    if (strcmp(pName, "_ChangeMap") == 0)
    {
        s_NextMap = std::string(Call.GetText(0)) + ", point " + std::to_string(Call.GetInt(1));
    }

    if (!s_bPrintsCalls)
    {
        return;
    }

    printf("%s", pName);

    for (int32_t Index = 0; Index < Call.m_Arguments.m_Count; ++Index)
    {
        ScriptValue& Value = Call.m_Arguments[Index];

        if (Value.m_Kind == ScriptValue::Kind::Text)
        {
            printf(" \"%s\"", Value.GetText());
        }
        else if (Value.m_Kind == ScriptValue::Kind::Number)
        {
            printf(" %.9g", Value.m_Number);
        }
        else
        {
            printf(" ?");
        }
    }

    putchar('\n');
}

bool CheckScripts(const Game& Installed, const char* pName, ScriptCheck What)
{
    s_bPrintsCalls = What == ScriptCheck::Trace;
    ScriptManager::SetTrace(&NoteCall);

    const std::vector<uint8_t> Library = ReadPackage(Installed, kLibraryName);
    const std::vector<std::string> Names = *pName != '\0' ? std::vector<std::string>{ pName } : FindScripts(Installed);

    if (What == ScriptCheck::Walk)
    {
        size_t Ways = 0;

        for (const std::string& Name : Names)
        {
            Ways += WalkScript(Installed, Name, Library);
        }

        printf("\n%zu ways from map to map in %zu scripts\n", Ways, Names.size());

        return Ways != 0;
    }

    CommandTotals Totals;
    size_t Loaded = 0;

    for (const std::string& Name : Names)
    {
        Loaded += RunScript(Installed, Name, Library, Totals) ? 1 : 0;
    }

    std::vector<std::pair<std::string, CommandTotal>> Sorted(Totals.begin(), Totals.end());
    std::stable_sort(Sorted.begin(), Sorted.end(),
                     [](const auto& Left, const auto& Right) { return Left.second.m_Scripts > Right.second.m_Scripts; });

    uint64_t Calls = 0;
    uint64_t BuiltCalls = 0;
    size_t Built = 0;
    size_t BuiltInSetUp = 0;
    puts("\nnot built, by the number of scripts that ask for them:");

    for (const auto& [Command, Total] : Sorted)
    {
        Calls += Total.m_Calls;
        BuiltCalls += Total.m_bIsBuilt ? Total.m_Calls : 0;
        Built += Total.m_bIsBuilt ? 1 : 0;
        BuiltInSetUp += Total.m_bIsBuilt && s_SetUpCommands.contains(Command) ? 1 : 0;

        if (!Total.m_bIsBuilt)
        {
            printf("  %3u scripts %6u calls  %s\n", Total.m_Scripts, Total.m_Calls, Command.c_str());
        }
    }

    printf("\n%zu of %zu scripts ran; they called %zu commands, of which %zu are built, %llu times, of which %llu reached one that is\n",
           Loaded, Names.size(), Sorted.size(), Built, Calls, BuiltCalls);
    printf("up to the end of their set-up they reach %zu commands; %zu of these are built\n", s_SetUpCommands.size(), BuiltInSetUp);

    return Loaded == Names.size();
}
