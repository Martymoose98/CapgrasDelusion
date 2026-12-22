#include "Scripts.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/CScriptMan.h"
#include "game/GameFlags.h"
#include "libtp/res/ResourcePack.h"

static constexpr const char* kFolder = "snow/script/";
static constexpr const char* kLibraryName = "__lib__";
static constexpr const char* kSharedMark = "__"; // the scripts that belong to no map start with it
static constexpr float kFrameSeconds = 1.0f / 30.0f;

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

/** @brief Runs one script and adds what it asked for to the totals. */
static bool RunScript(const Game& Installed, const std::string& Name, const std::vector<uint8_t>& Library, CommandTotals& Totals)
{
    static constexpr int32_t kEntrance = 1;
    static constexpr int32_t kLongestStart = 60 * 30; // frames
    static constexpr int32_t kFramesAfterStart = 10 * 30;

    const std::vector<uint8_t> Package = ReadPackage(Installed, Name);
    CScriptMan& Scripts = CScriptMan::GetInstance();
    PhaseScriptManager& Phase = Scripts.GetPhase();
    GameFlags::GetInstance().Clear();
    Scripts.SetPause(0);

    ScriptCallbacks::Frame Frame;
    Frame.m_DeltaSeconds = kFrameSeconds;
    Scripts.SetFrame(Frame, kEntrance);

    if (!Phase.Open(Name.c_str(), Package, Library))
    {
        printf("%-28s could not be loaded\n", Name.c_str());
        return false;
    }

    tp::K_MATH::CMatrix Place;
    Frame.m_bHasPlayer = Scripts.FindPoint(kEntrance, Place);
    Frame.m_Player = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    Frame.m_PlayerBefore = Frame.m_Player;
    Phase.Start();

    int32_t StartFrames = 0;
    int32_t FramesLeft = kLongestStart;

    for (; FramesLeft > 0 && !Phase.HasEnded(); --FramesLeft)
    {
        const bool WasStarting = Phase.GetStep() <= PhaseScriptManager::Step::StartRuns;
        Frame.m_bTimersPaused = (Scripts.GetPause() & (CScriptMan::Pause_Scripts | CScriptMan::Pause_Timers)) != 0;
        Scripts.SetFrame(Frame, kEntrance);
        Phase.Update(Frame, true, (Scripts.GetPause() & CScriptMan::Pause_Scripts) != 0);
        ++StartFrames;

        if (WasStarting && Phase.GetStep() > PhaseScriptManager::Step::StartRuns)
        {
            break;
        }
    }

    const bool HasStarted = Phase.GetStep() > PhaseScriptManager::Step::StartRuns;

    for (int32_t Index = 0; Index < kFramesAfterStart && HasStarted && !Phase.HasEnded(); ++Index)
    {
        Frame.m_bTimersPaused = (Scripts.GetPause() & (CScriptMan::Pause_Scripts | CScriptMan::Pause_Timers)) != 0;
        Scripts.SetFrame(Frame, kEntrance);
        Phase.Update(Frame, true, (Scripts.GetPause() & CScriptMan::Pause_Scripts) != 0);
    }

    size_t Missing = 0;
    size_t Built = 0;

    for (const auto& [Command, Usage] : Phase.GetMachine().GetUsage())
    {
        CommandTotal& Total = Totals[Command];
        Total.m_Calls += Usage.m_Calls;
        Total.m_bIsBuilt = Usage.m_bIsBuilt;
        ++Total.m_Scripts;
        (Usage.m_bIsBuilt ? Built : Missing) += 1;
    }

    printf("%-28s start %s after %4d frames; commands: %3zu built, %3zu not; waits for %3zu things, %4zu places\n", Name.c_str(),
           HasStarted ? "ended" : "still runs", StartFrames, Built, Missing, ScriptCallbacks::GetInstance().GetCount(),
           Scripts.GetTable(CScriptMan::Table_Map).GetAreas().size() + Scripts.GetTable(CScriptMan::Table_Camera).GetAreas().size());

    Phase.Close();
    ScriptCallbacks::GetInstance().Clear();

    return true;
}

/** @brief Sees every command before it runs. Its line has its name and its arguments, texts in quotes. */
static void NoteCall(const char* pName, ScriptCall& Call)
{
    if (CScriptMan::GetInstance().GetPhase().GetStep() <= PhaseScriptManager::Step::StartRuns)
    {
        s_SetUpCommands.insert(pName);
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

bool CheckScripts(const Game& Installed, const char* pName, bool IsTraced)
{
    s_bPrintsCalls = IsTraced;
    ScriptManager::SetTrace(&NoteCall);

    const std::vector<uint8_t> Library = ReadPackage(Installed, kLibraryName);
    const std::vector<std::string> Names = *pName != '\0' ? std::vector<std::string>{ pName } : FindScripts(Installed);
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
