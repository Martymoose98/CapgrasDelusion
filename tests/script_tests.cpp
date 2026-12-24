/**
 * @brief Checks of the script machine that need no game files. Ours: the scripts in here are written for the test. A failed check prints
 * its line; the exit code is the number of failures.
 */
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/ActionTargets.h"
#include "game/ActorKinds.h"
#include "game/ActorMan.h"
#include "game/ActorRanges.h"
#include "game/ActorState.h"
#include "game/CActorEagle.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorMachomanLeader.h"
#include "game/CCamera.h"
#include "game/CFixPositionCamera.h"
#include "game/CScriptCamera.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/Destinations.h"
#include "game/DropItems.h"
#include "game/EnemyGroups.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/LevelCameras.h"
#include "game/PlaceMath.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptCommands.h"
#include "game/ScriptManager.h"
#include "game/ScriptScenes.h"
#include "game/ScriptTable.h"
#include "libtp/res/Kpk.h"
#include "tagscript/TagScriptMachine.h"

static int32_t s_Failures = 0;

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static void Check(bool Passed, const char* Condition, int32_t Line)
{
    if (!Passed)
    {
        printf("line %d: %s\n", Line, Condition);
        ++s_Failures;
    }
}

static std::span<const uint8_t> AsBytes(std::string_view Text)
{
    return { reinterpret_cast<const uint8_t*>(Text.data()), Text.size() };
}

/** @brief What the test's commands were called with. */
static std::vector<std::string> s_Calls;

static void Mark(ScriptCall& Call)
{
    s_Calls.push_back(std::to_string(Call.m_Arguments.m_Count) + ":" + Call.GetText(0));
}

static void Sum(ScriptCall& Call)
{
    Call.Answer(Call.GetInt(0) + Call.GetInt(1));
}

/** @brief Counts its argument down, one a frame. */
static bool CountDown(ScriptCall& Call)
{
    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Call.m_Kept[0].Set(Call.GetInt(0));
        Call.m_State.m_Step = 1;
    }

    const int32_t Left = Call.m_Kept[0].GetInt();
    Call.m_Kept[0].Set(Left - 1);

    return Left > 0;
}

static constexpr ScriptCommand kCommands[] = { { "_Mark", &Mark }, { "_Sum", &Sum }, { "_CountDown", &CountDown } };

static void TestValues(void)
{
    ScriptValue Value;
    CHECK(Value.GetInt() == 0 && Value.GetFloat() == 0.0f && Value.GetText()[0] == '\0');

    Value.SetNumber(-2.75);
    CHECK(Value.GetInt() == -2 && Value.GetFloat() == -2.75f && strcmp(Value.GetText(), "-2.750000") == 0);

    Value.Set(12);
    CHECK(Value.GetInt() == 12 && Value.GetFloat() == 12.0f && strcmp(Value.GetText(), "12") == 0);

    Value.Set(std::string(200, 'x').c_str());
    CHECK(strlen(Value.GetText()) == ScriptValue::kLongestText && Value.GetInt() == 0);

    ScriptValues Values;

    for (int32_t Index = 0; Index < 20; ++Index)
    {
        Values.Add(Index);
    }

    CHECK(Values.m_Count == 13 && Values[12].GetInt() == 12);
}

static void TestCalls(void)
{
    static constexpr std::string_view kScript = "function run(a, b)\n"
                                                "    _Mark(a) _Mark(b, 1, 2)\n"
                                                "    _CountDown(2)\n"
                                                "    _Mark(\"later\")\n"
                                                "    _CountDown(0)\n"
                                                "    _Mark(_Sum(20, 3) * 2)\n"
                                                "    return math.floor(2.5), \"end\"\n"
                                                "end\n";
    ScriptManager Machine;
    CHECK(!Machine.Begin("run") && !Machine.Resume());
    CHECK(Machine.Open());
    Machine.Register(kCommands);
    CHECK(Machine.RunChunk(AsBytes(kScript), "test"));
    CHECK(!Machine.Begin("nobody") && !Machine.IsRunning());

    ScriptValues Arguments;
    Arguments.Add(5);
    Arguments.Add("text");
    s_Calls.clear();
    CHECK(Machine.Begin("run", &Arguments) && Machine.IsRunning());
    CHECK(s_Calls.empty());

    ScriptValues Answers;
    CHECK(Machine.Resume(&Answers) && s_Calls == std::vector<std::string>({ "1:5.000000", "3:text" }));
    CHECK(Machine.Resume(&Answers) && s_Calls.size() == 2);
    CHECK(!Machine.Resume(&Answers) && s_Calls.size() == 4 && s_Calls[2] == "1:later" && s_Calls[3] == "1:46.000000");
    CHECK(Answers.m_Count == 2 && Answers[0].GetInt() == 2 && strcmp(Answers[1].GetText(), "end") == 0);
    CHECK(!Machine.IsRunning() && !Machine.Resume());
}

static void TestGaps(void)
{
    static constexpr std::string_view kScript = "function gaps()\n"
                                                "    local a, b = _NotThere(1), _NotThere()\n"
                                                "    if a == 0 and b == 0 and nothing == nil then _Mark(\"both\") end\n"
                                                "end\n"
                                                "function wrong() _Mark(\"before\") nothing() _Mark(\"after\") end\n";
    ScriptManager Machine;
    Machine.Open();
    Machine.Register(kCommands);
    CHECK(Machine.RunChunk(AsBytes(kScript), "test"));

    s_Calls.clear();
    CHECK(Machine.Begin("gaps") && !Machine.Resume() && s_Calls == std::vector<std::string>({ "1:both" }));
    CHECK(Machine.GetUsage().size() == 2 && Machine.GetUsage().at("_NotThere").m_Calls == 2);
    CHECK(!Machine.GetUsage().at("_NotThere").m_bIsBuilt && Machine.GetUsage().at("_Mark").m_bIsBuilt);

    // An error ends the function that has it; the machine goes on.
    s_Calls.clear();
    CHECK(Machine.Begin("wrong") && !Machine.Resume() && s_Calls == std::vector<std::string>({ "1:before" }));
    CHECK(Machine.Begin("gaps") && !Machine.Resume() && s_Calls.size() == 2);

    CHECK(!Machine.RunChunk(AsBytes("this is no Lua"), "test"));

    // Close in the middle of a wait, and start again.
    CHECK(Machine.RunChunk(AsBytes("function wait() _CountDown(9) end"), "test") && Machine.Begin("wait") && Machine.Resume());
    Machine.Close();
    CHECK(!Machine.IsOpen() && !Machine.Resume());
    CHECK(Machine.Open() && !Machine.Begin("gaps"));
}

/** @brief A compiled script the way the game has them: `_Mark(7)`, with sizes of so many bytes. */
static std::vector<uint8_t> MakeCompiled(uint8_t SizeOfSize)
{
    static constexpr uint8_t kHeader[] = { 0x1B, 'L', 'u', 'a', 0x50, 1, 4, 0, 4, 6, 8, 9, 9, 8 };
    static constexpr size_t kSizeOfSizePlace = 7;
    static constexpr double kTestNumber = 3.14159265358979323846E7;
    std::vector<uint8_t> File(std::begin(kHeader), std::end(kHeader));
    File[kSizeOfSizePlace] = SizeOfSize;

    const auto Add = [&File](const auto& Value)
    {
        const auto* const pFirst = reinterpret_cast<const uint8_t*>(&Value);
        File.insert(File.end(), pFirst, pFirst + sizeof(Value));
    };

    const auto AddSize = [&File, SizeOfSize](uint8_t Size)
    {
        File.push_back(Size);
        File.insert(File.end(), SizeOfSize - 1, 0);
    };

    static constexpr uint8_t kFunction[] = { 0, 0, 0, 0, /* values from outside, parameters, more of them */ 0, 0, 0, /* stack */ 2 };
    static constexpr char kName[] = "_Mark";
    static constexpr uint8_t kNumber = 3, kText = 4;
    static constexpr int32_t kNone = 0;

    // GETGLOBAL, LOADK, CALL with one argument, RETURN
    static constexpr std::array<uint32_t, 4> kCode = { 0x00000005, 0x01000041, 0x00010059, 0x0000801B };

    Add(kTestNumber);
    AddSize(0); // no name
    Add(kFunction);
    Add(kNone); // lines
    Add(kNone); // locals
    Add(kNone); // names of values from outside
    Add(int32_t{ 2 });
    File.push_back(kText);
    AddSize(sizeof(kName));
    Add(kName);
    File.push_back(kNumber);
    Add(7.0);
    Add(kNone); // functions
    Add(static_cast<int32_t>(kCode.size()));
    Add(kCode);

    return File;
}

static void TestCompiled(void)
{
    static constexpr uint8_t kSizeOfTheGame = 4;
    ScriptManager Machine;
    Machine.Open();
    Machine.Register(kCommands);

    s_Calls.clear();
    CHECK(Machine.RunChunk(MakeCompiled(kSizeOfTheGame), "test") && s_Calls == std::vector<std::string>({ "1:7.000000" }));
    CHECK(!Machine.RunChunk(MakeCompiled(sizeof(size_t)), "test") && s_Calls.size() == 1);
}

using Callbacks = ScriptCallbacks;
using Kind = ScriptCallbacks::Kind;
using Mode = ScriptCallbacks::Mode;
using tp::K_MATH::CVector;

static ScriptArea MakeArea(ScriptArea::Shape Shape, bool HeightCounts, int32_t Number)
{
    ScriptArea Area = {};
    Area.m_Center = { 10.0f, 5.0f, 20.0f };
    Area.m_HalfWidth = 4.0f;
    Area.m_HalfHeight = 1.0f;
    Area.m_HalfDepth = 2.0f;
    Area.m_Number = Number;
    Area.m_Flags = static_cast<uint32_t>(Shape) | (HeightCounts ? ScriptArea::kHeightCounts : 0);

    return Area;
}

static void TestAreas(void)
{
    using Shape = ScriptArea::Shape;
    const auto IsIn = [](const ScriptArea& Area, const CVector& Point) { return Area.IsReached(Point, Point); };

    ScriptArea Box = MakeArea(Shape::Box, true, 1);
    CHECK(IsIn(Box, { 13.9f, 5.9f, 21.9f }) && !IsIn(Box, { 14.1f, 5.0f, 20.0f }) && !IsIn(Box, { 10.0f, 5.0f, 22.1f }));
    CHECK(!IsIn(Box, { 10.0f, 6.1f, 20.0f }) && IsIn(MakeArea(Shape::Box, false, 1), { 10.0f, 600.0f, 20.0f }));

    // Turned by a quarter, its width lies along z.
    Box.m_Angle = std::numbers::pi_v<float> / 2.0f;
    CHECK(IsIn(Box, { 10.0f, 5.0f, 23.9f }) && !IsIn(Box, { 13.9f, 5.0f, 20.0f }));

    // Turned to the left by an eighth: its width points to where +x goes on such a turn, which is towards -z.
    Box.m_Angle = std::numbers::pi_v<float> / 4.0f;
    CHECK(IsIn(Box, { 12.5f, 5.0f, 17.5f }) && !IsIn(Box, { 12.5f, 5.0f, 22.5f }));

    CHECK(IsIn(MakeArea(Shape::Ball, true, 1), { 10.0f, 8.9f, 20.0f }) && !IsIn(MakeArea(Shape::Ball, true, 1), { 13.0f, 8.0f, 20.0f }));
    CHECK(IsIn(MakeArea(Shape::Ball, false, 1), { 13.0f, 80.0f, 20.0f }));
    CHECK(IsIn(MakeArea(Shape::Cylinder, true, 1), { 13.9f, 5.9f, 20.0f }) &&
          !IsIn(MakeArea(Shape::Cylinder, true, 1), { 13.9f, 6.1f, 20.0f }));

    // A gate along x, from 10 to 14, two metres up and down.
    // Out of a box of 2 by 4, straight on and to the side, and out of a ball.
    ScriptArea Way = MakeArea(Shape::Box, true, 1);
    Way.m_HalfWidth = 1.0f;
    Way.m_HalfDepth = 2.0f;
    Way.m_Angle = 0.0f;
    CHECK(std::abs(Way.GetWayToEdge({ 0.0f, 0.0f, 1.0f }) - 2.0f) < 1e-5f);
    CHECK(std::abs(Way.GetWayToEdge({ -1.0f, 0.0f, 0.0f }) - 1.0f) < 1e-5f);
    CHECK(MakeArea(Shape::Ball, true, 1).GetWayToEdge({ 1.0f, 0.0f, 0.0f }) == MakeArea(Shape::Ball, true, 1).m_HalfWidth);

    ScriptArea Gate = MakeArea(Shape::Line, true, 1);
    Gate.m_Unknown0C = 14.0f;
    Gate.m_HalfWidth = 5.0f;
    Gate.m_HalfHeight = 20.0f;
    Gate.m_HalfDepth = 2.0f;
    CHECK(Gate.IsReached({ 12.0f, 5.0f, 21.0f }, { 12.0f, 5.0f, 19.0f }) && Gate.IsReached({ 12.0f, 5.0f, 19.0f }, { 12.0f, 5.0f, 21.0f }));
    CHECK(!Gate.IsReached({ 12.0f, 5.0f, 23.0f }, { 12.0f, 5.0f, 21.0f }));
    CHECK(!Gate.IsReached({ 9.0f, 5.0f, 21.0f }, { 9.0f, 5.0f, 19.0f }));
    CHECK(!Gate.IsReached({ 12.0f, 8.0f, 21.0f }, { 12.0f, 8.0f, 19.0f }) && !IsIn(Gate, { 12.0f, 5.0f, 20.0f }));

    // The same in the floor: two metres to both sides, and one falls through it.
    Gate.m_Angle = 1.0f;
    CHECK(Gate.IsReached({ 12.0f, 4.0f, 21.0f }, { 12.0f, 6.0f, 21.0f }));
    CHECK(!Gate.IsReached({ 12.0f, 6.5f, 21.0f }, { 12.0f, 6.5f, 19.0f }));

    const ScriptLevelArea Tilted = { 1, false, true, { 1.0f, 2.0f, 3.0f }, {}, { 2.0f, 0.5f, 1.0f } };
    CHECK(Tilted.Contains({ 2.9f, 2.4f, 3.9f }) && !Tilted.Contains({ 1.0f, 2.6f, 3.0f }) && !Tilted.Contains({ 1.0f, 2.0f, 4.1f }));

    const ScriptLevelArea Pipe = { 1, true, true, { 1.0f, 2.0f, 3.0f }, {}, { 0.5f, 2.0f, 0.0f } };
    CHECK(Pipe.Contains({ 1.1f, 2.4f, 3.0f }) && Pipe.Contains({ 4.9f, 2.0f, 3.4f }) && !Pipe.Contains({ 5.1f, 2.0f, 3.0f }));
    CHECK(!Pipe.Contains({ 0.9f, 2.0f, 3.0f }) && !Pipe.Contains({ 3.0f, 2.6f, 3.0f }));
}

/** @brief Enemies of a group spread over their area. docs/formats/scripts.md tells of the check against the game. */
static void TestGroups(void)
{
    const auto IsApart = [](const std::vector<CVector>& Places)
    {
        for (size_t First = 0; First < Places.size(); ++First)
        {
            for (size_t Second = First + 1; Second < Places.size(); ++Second)
            {
                if (Places[First] == Places[Second])
                {
                    return false;
                }
            }
        }

        return true;
    };

    using Shape = ScriptArea::Shape;

    for (const Shape What : { Shape::Box, Shape::Ball, Shape::Cylinder })
    {
        ScriptArea Area = MakeArea(What, true, 1);
        Area.m_Angle = 1.0f;

        const std::vector<CVector> Places = EnemyGroups::DrawPlaces(Area, 20);
        CHECK(Places.size() == 20 && IsApart(Places));
        CHECK(std::all_of(Places.begin(), Places.end(),
                          [&Area](const CVector& Place)
                          {
                              const CVector Raised = { Place.m_X, Area.m_Center.m_Y, Place.m_Z };
                              return Area.IsReached(Raised, Raised);
                          }));
        CHECK(EnemyGroups::DrawPlaces(Area, 1) == std::vector<CVector>{ Area.m_Center } && EnemyGroups::DrawPlaces(Area, 0).empty());
    }

    // Two kinds in one place share it, the third line has its own.
    const ScriptArea Here = MakeArea(Shape::Box, true, 1);
    const ScriptArea There = MakeArea(Shape::Ball, true, 2);
    const std::vector<EnemyPlace> Places = EnemyGroups::Spread({ { 7, &Here, 2 }, { 8, &Here, 3 }, { 9, &There, 1 } });
    CHECK(Places.size() == 6 && Places[1].m_Enemy == 7 && Places[2].m_Enemy == 8 && Places[5].m_Enemy == 9);
    CHECK(Places[0].m_Turn == 0.5f && Places[1].m_Turn == 1.0f && Places[5].m_Turn == 1.0f);

    std::vector<CVector> Shared;

    for (const EnemyPlace& Place : Places)
    {
        Shared.push_back(Place.m_Place.GetColumn(tp::K_MATH::kTranslationColumn));
    }

    CHECK(Shared.back() == There.m_Center);
    Shared.pop_back();
    CHECK(IsApart(Shared));
}

/** @brief The names of all that is to be called now, one behind the other. */
static std::string TakeAll(Callbacks& Waiting)
{
    std::string Names;

    while (const auto Next = Waiting.TakeNext(false))
    {
        Names += Next->m_Function + " ";
    }

    return Names;
}

static void TestCallbacks(void)
{
    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    Callbacks::Frame Frame;
    Frame.m_DeltaSeconds = 0.25f;

    Waiting.Add("once", 1, Kind::Timer, Mode::Once, { 0.5f }, Frame);
    Waiting.Add("always", 2, Kind::Timer, Mode::Always, { 0.25f }, Frame);
    Waiting.Add("real", 3, Kind::RealTimer, Mode::Once, { 0.5f }, Frame);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "always ");
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "real once always " && Waiting.GetCount() == 1);

    Frame.m_bTimersPaused = true;
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting).empty());
    Frame.m_bTimersPaused = false;

    ScriptValues Arguments;
    Arguments.Add(2);
    Arguments.Add("what");
    Waiting.SetArguments(2, Arguments);
    Waiting.Update(Frame);
    const auto Next = Waiting.TakeNext(false);
    CHECK(Next && Next->m_Arguments.m_Count == 2 && strcmp(Next->m_Arguments.m_Values[1].m_Text, "what") == 0);

    // A message is lost if nobody waits for it, and comes before a timer.
    Waiting.AnnounceMessage(7);
    Waiting.Add("message", 4, Kind::Message, Mode::Once, { 7.0f }, Frame);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "always ");
    Waiting.AnnounceMessage(7);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "message always ");

    Waiting.Remove(2);
    CHECK(Waiting.GetCount() == 0);
    Waiting.Request("now", &Arguments);
    CHECK(TakeAll(Waiting) == "now ");

    // Places: number 5 is one metre round the zero point.
    Waiting.AddLevelArea({ 5, false, false, {}, {}, { 1.0f, 1.0f, 1.0f } });
    Waiting.Add("in", 1, Kind::EnterArea, Mode::Always, { 5.0f, 0.0f }, Frame);
    Waiting.Add("out", 2, Kind::LeaveArea, Mode::Always, { 5.0f }, Frame);
    const auto Go = [&](float X)
    {
        Frame.m_bHasPlayer = true;
        Frame.m_PlayerBefore = std::exchange(Frame.m_Player, { X, 0.0f, 0.0f });
        Waiting.Update(Frame);

        return TakeAll(Waiting);
    };

    CHECK(Go(3.0f).empty() && Go(0.5f) == "in " && Go(0.2f).empty() && Go(3.0f) == "out " && Go(0.0f) == "in ");
    Waiting.DisableArea(5);
    CHECK(Go(0.1f) == "out ");
    Waiting.EnableArea(5);
    CHECK(Go(0.0f) == "in ");

    // Whoever is inside already: counts for the first command, not for the second.
    Waiting.Remove("");
    Waiting.Add("here", 1, Kind::EnterArea, Mode::Once, { 5.0f, 0.0f }, Frame);
    Waiting.Add("not here", 1, Kind::EnterArea, Mode::Once, { 5.0f, 1.0f }, Frame);
    CHECK(Go(0.0f) == "here " && Go(3.0f).empty() && Go(0.0f) == "not here ");

    for (size_t Index = 0; Index < 2 * Callbacks::kCapacity; ++Index)
    {
        Waiting.Add("many", 9, Kind::Timer, Mode::Once, { 1.0f }, Frame);
    }

    CHECK(Waiting.GetCount() == Callbacks::kCapacity);
    Waiting.Clear();
}

/** @brief A package with one text in it, under a name. */
static std::vector<uint8_t> MakePackage(std::string_view Name, std::string_view Text)
{
    static constexpr uint32_t kNameSize = 32;
    static constexpr uint32_t kPartStart = 128;
    std::vector<uint8_t> File;

    const auto Add = [&File](const void* pBytes, size_t Count)
    { File.insert(File.end(), static_cast<const uint8_t*>(pBytes), static_cast<const uint8_t*>(pBytes) + Count); };

    const tp::res::KpkHeader Header = { { 'K', 'P' }, tp::res::KpkHeader::kNarrow, 'y', 1, 0 };
    const uint32_t Numbers[] = { kPartStart, static_cast<uint32_t>(Text.size()), kNameSize };
    Add(&Header, sizeof(Header));
    Add(Numbers, sizeof(Numbers));
    Add(Name.data(), Name.size());
    File.resize(kPartStart);
    Add(Text.data(), Text.size());

    return File;
}

static void TestPhase(void)
{
    const std::vector<uint8_t> Library = MakePackage("__lib__.lub", "function LIB_Two() return 2 end");
    const std::vector<uint8_t> Package = MakePackage("TEST.lub", "function load() _GameFlagOn(1) end\n"
                                                                 "function start()\n"
                                                                 "    _SetTimerCallback(\"tick\", 1, 1, 0.1)\n"
                                                                 "    _Wait(0.2) _GameFlagOn(LIB_Two()) _PauseOn(1)\n"
                                                                 "    _Wait1Frame() _GameFlagOn(3)\n"
                                                                 "end\n"
                                                                 "function tick()\n"
                                                                 "    _GameCounterInc(0)\n"
                                                                 "    if _GetGameCounter(0) == 3 then _RemoveCallbackFromId(1) end\n"
                                                                 "end\n");
    GameProgress& Progress = GameProgress::GetInstance();
    CScriptMan& Scripts = CScriptMan::GetInstance();
    PhaseScriptManager& Phase = Scripts.GetPhase();
    Progress.StartNewGame();

    ScriptCallbacks::Frame Frame;
    Frame.m_DeltaSeconds = 0.1f;
    Scripts.SetFrame(Frame);
    CHECK(!Phase.Open("OTHER", Package, Library) && Phase.Open("TEST", Package, Library));

    const auto IsOn = [&Progress](int32_t Flag) { return Progress.IsFlagOn(GameProgress::Set::Game, Flag); };
    const auto Step = [&](int32_t Frames, bool HasMapBegun)
    {
        for (int32_t Index = 0; Index < Frames; ++Index)
        {
            Phase.Update(Frame, HasMapBegun, (Scripts.GetPause() & CScriptMan::Pause_Scripts) != 0);
        }
    };

    CHECK(IsOn(1) && !IsOn(2));
    Phase.Start();
    Step(3, false);
    CHECK(Phase.GetStep() == PhaseScriptManager::Step::MapAwaited);
    Step(2, true);
    CHECK(!IsOn(2) && Phase.GetStep() == PhaseScriptManager::Step::StartRuns);

    // The pause holds the script in the middle of `start`.
    Step(5, true);
    CHECK(IsOn(2) && !IsOn(3) && Phase.GetStep() == PhaseScriptManager::Step::StartHeld);
    Scripts.SetPause(0);
    Step(1, true);
    CHECK(IsOn(3) && Phase.GetStep() > PhaseScriptManager::Step::StartRuns);

    Step(20, true);
    CHECK(Progress.GetCounter(GameProgress::Set::Game, 0) == 3 && ScriptCallbacks::GetInstance().GetCount() == 0);

    Phase.RequestEnd();
    Step(3, true);
    CHECK(Phase.HasEnded());
    Phase.Close();
    ScriptCallbacks::GetInstance().Clear();
}

static void TestActionTargets(void)
{
    ActionTargets& Targets = ActionTargets::GetInstance();
    ScriptCallbacks& Waiting = ScriptCallbacks::GetInstance();
    Waiting.Clear();

    // A door at 10 metres along z that looks back at the player, who has to look at it.
    ActionTarget Door;
    Door.m_Id = 1;
    Door.m_Place = tp::K_MATH::MakeRotationY(std::numbers::pi_v<float>);
    Door.m_Place.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 0.0f, 10.0f });
    Door.m_Reach = 1.5f;
    Door.m_ReachUp = 2.0f;
    Door.m_LeastPlayerFacing = 0.0f;
    Door.m_LeastFacing = 0.5f;
    Targets.Add(Door);

    ActionTarget Sign = Door; // nearer, but from behind
    Sign.m_Id = 2;
    Sign.m_Place = {};
    Sign.m_Place.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 0.0f, 9.5f });
    Targets.Add(Sign);

    ScriptCallbacks::Frame Frame;
    Waiting.Add("door", 1, Kind::ActionTarget, Mode::Once, {}, Frame);

    const auto StandAt = [&Targets](float X, float Y, float Z, float Angle)
    {
        tp::K_MATH::CMatrix Player = tp::K_MATH::MakeRotationY(Angle);
        Player.SetColumn(tp::K_MATH::kTranslationColumn, { X, Y, Z });
        Targets.Update(&Player, 0.5f, false);

        return Targets.GetCurrent() != nullptr ? Targets.GetCurrent()->m_Id : 0;
    };

    CHECK(StandAt(0.0f, 0.0f, 8.1f, 0.0f) == 1 && StandAt(0.0f, 0.0f, 7.9f, 0.0f) == 0);
    CHECK(StandAt(0.0f, 2.1f, 8.5f, 0.0f) == 0 && StandAt(0.0f, 0.0f, 8.5f, std::numbers::pi_v<float>) == 0);
    CHECK(StandAt(1.5f, 0.0f, 9.8f, -1.5f) == 0 && !Targets.Press(nullptr)); // too far to the side of the door

    CHECK(StandAt(0.0f, 0.0f, 8.5f, 0.0f) == 1 && Targets.Press(nullptr));
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "door " && Targets.GetTargets().size() == 1 && StandAt(0.0f, 0.0f, 8.5f, 0.0f) == 0);

    // What the script takes back goes with its place.
    Waiting.Add("sign", 2, Kind::ActionTarget, Mode::Always, {}, Frame);
    Waiting.Remove("sign");
    CHECK(Targets.GetTargets().empty());
    Waiting.Clear();

    // Somebody who takes the place away as soon as they hear of it, as an animal does that is caught. Nobody else's goes with it.
    class Lizard final : public CActor
    {
    public:
        int32_t HandleMessage(const ActorMessage& Message) override
        {
            m_Heard = Message.m_Number == ActorMessage::kUsed ? Message.m_Value : 0;
            ActionTargets::GetInstance().RemoveOf(GetHandle());

            return 1;
        }

        int32_t m_Heard = 0;
    };

    static constexpr int32_t kCatches = 9;
    Lizard Caught;
    Lizard Free;
    ActionTarget Catch;
    Catch.m_Id = ActionTarget::kNoId;
    Catch.m_Symbol = kCatches;
    Catch.m_Reach = 1.0f;
    Catch.m_ReachUp = -1.0f;
    Free.SetPosition({ 0.0f, 0.0f, 50.0f });

    for (const Lizard* const pLizard : { &Free, &Caught })
    {
        Catch.m_Actor = pLizard->GetHandle();
        Targets.Add(Catch);
    }

    const tp::K_MATH::CMatrix Player;
    Targets.Update(&Player, 0.5f, false);
    CHECK(Targets.GetCurrent() != nullptr && Targets.Press(nullptr) && Caught.m_Heard == kCatches && Free.m_Heard == 0);
    CHECK(Targets.GetTargets().size() == 1 && Targets.GetTargets()[0].m_Actor == Free.GetHandle());
    Targets.Clear();
}

static void TestProgress(void)
{
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    using Set = GameProgress::Set;

    Progress.SetFlag(Set::Game, 2047, true);
    Progress.SetFlag(Set::Snow, 64, true);
    Progress.SetFlag(Set::Game, 2048, true);
    CHECK(Progress.IsFlagOn(Set::Game, 2047) && !Progress.IsFlagOn(Set::Snow, 2047) && Progress.IsFlagOn(Set::Snow, 64));
    CHECK(!Progress.IsFlagOn(Set::Game, 2048) && !Progress.IsFlagOn(Set::Game, -1));
    CHECK(Progress.GetData().m_Flags[31] == 1ull << 63 && Progress.GetData().m_SnowFlags[1] == 1);

    Progress.SetCounter(Set::Snow, 255, 257);
    CHECK(Progress.GetCounter(Set::Snow, 255) == 1 && Progress.GetCounter(Set::Snow, 256) == 0);

    Progress.AddMoney(500);
    Progress.AddMoney(-700);
    CHECK(Progress.GetData().m_Money == 0);
    Progress.AddMoney(20000000);
    CHECK(Progress.GetData().m_Money == 9999999);

    CHECK(Progress.GetLife() == 100); // of whoever begins; without the table of the levels more would be possible, in retail too
    Progress.SetLife(-5);
    CHECK(Progress.GetLife() == 0 && Progress.GetData().m_Life[1] != 0);
    Progress.SetLife(1000000);
    CHECK(Progress.GetLife() == Progress.GetMaxLife());

    // A restart takes back what was found since, but neither the time nor what is in the player's hands.
    Progress.SetItemCount(3, 5);
    Progress.SetMagic(1, true);
    Progress.SetMagic(2, true);
    Progress.Backup();
    Progress.SetItemCount(3, 9);
    Progress.SetMagic(4, true);
    Progress.GetData().m_PlaySeconds = 77.0;
    Progress.GetData().m_MagicSlots[0] = 1; // had it then
    Progress.GetData().m_MagicSlots[1] = 4; // did not
    Progress.GetData().m_Weapon = 13;
    Progress.Restore();
    CHECK(Progress.GetItemCount(3) == 5 && Progress.HasMagic(2) && !Progress.HasMagic(4));
    CHECK(Progress.GetData().m_PlaySeconds == 77.0 && Progress.GetData().m_Weapon == 13);
    CHECK(Progress.GetData().m_MagicSlots[0] == 1 && Progress.GetData().m_MagicSlots[1] == 3);

    // Kaine has things of her own.
    Progress.GetData().m_bIsKaineStory = 1;
    CHECK(Progress.GetItemCount(3) == 0 && Progress.HasMagic(11) && Progress.HasMagic(2) && !Progress.HasMagic(3));
    Progress.StartNewGame();
}

static void TestFade(void)
{
    ScreenFade Fade;
    const auto Pass = [&Fade](int32_t Frames)
    {
        for (int32_t Index = 0; Index < Frames; ++Index)
        {
            Fade.Update(0.125f);
        }
    };

    CHECK(Fade.IsDone() && Fade.GetCover() == 0.0f);

    Fade.HidePicture(ScreenFade::Colour::Black, 1.0f);
    CHECK(!Fade.IsDone());
    Pass(4);
    CHECK(fabsf(Fade.GetCover() - 0.5f) < 1e-3f);
    Pass(4);
    CHECK(Fade.GetCover() == 1.0f && !Fade.IsDone());
    Pass(4); // one to end, two to wait
    CHECK(Fade.IsDone());

    // The other way it waits first. Turned round half way, it needs half as long.
    Fade.ShowPicture(ScreenFade::Colour::Black, 1.0f);
    Pass(2);
    CHECK(Fade.GetCover() == 1.0f);
    Pass(4);
    CHECK(fabsf(Fade.GetCover() - 0.5f) < 1e-3f);
    Fade.HidePicture(ScreenFade::Colour::Black, 1.0f);
    Pass(4);
    CHECK(Fade.GetCover() == 1.0f);

    // Another colour begins at its own start, and no time at all is at once.
    Fade.HidePicture(ScreenFade::Colour::White, 0.0f);
    CHECK(Fade.GetCover() == 1.0f && Fade.IsWhite());
    Fade.HidePicture(ScreenFade::Colour::Black, 1.0f);
    CHECK(Fade.GetCover() == 0.0f);
}

/** @brief Somebody with a talk can be used wherever they go, hears of it once, and takes the place along when they are gone. */
static void TestTalk(void)
{
    ActionTargets& Targets = ActionTargets::GetInstance();
    Targets.Clear();
    ActorMan& Actors = ActorMan::GetInstance();
    auto& Person = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    Person.SetTalkDistance(1.0f);

    Person.SetTalk(1, 500);
    CHECK(Targets.GetTargets().empty() && Person.GetTalk(0) == CActorHumanNpc::kNoTalk && Person.GetTalk(1) == 500);
    Person.SetTalk(0, 400);
    Person.SetTalk(0, 401);
    CHECK(Targets.GetTargets().size() == 1 && Person.GetTalk(0) == 401 && Person.GetTalk(2) == CActorHumanNpc::kNoTalk);

    tp::K_MATH::CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 5.0f, 0.0f, 5.0f });
    Person.SetMatrix(Place);
    tp::K_MATH::CMatrix Player;
    Player.SetColumn(tp::K_MATH::kTranslationColumn, { 5.0f, 0.0f, 4.0f });
    Targets.Update(&Player, 0.5f, false);
    CHECK(Targets.Press(nullptr) && Person.TakeSpokenTo() && !Person.TakeSpokenTo());

    Person.SetTalk(0, -1);
    CHECK(Targets.GetTargets().empty() && Person.GetTalk(0) == CActorHumanNpc::kNoTalk && Person.GetTalk(1) == 500);
    Person.SetTalk(0, 402);
    Actors.Remove(Person);
    CHECK(Targets.GetTargets().empty());
    Actors.DeleteAll();
}

/** @brief A script leads somebody. Without a model there is no way in the motions, so nobody comes far. */
static void TestLeading(void)
{
    using ActionKind = snow::ScriptAction::Kind;
    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr float kQuarter = std::numbers::pi_v<float> / 2.0f;

    ActorMan& Actors = ActorMan::GetInstance();
    auto& Person = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    Person.GetRunner().SetSpeeds({ 1.0f, 4.0f, std::numbers::pi_v<float>, 0.0f });

    int32_t DoneCount = 0;
    const auto OnDone = [&DoneCount](void) { ++DoneCount; };

    const auto Run = [&Person](float Seconds)
    {
        for (float Time = 0.0f; Time < Seconds; Time += kFrame)
        {
            Person.Execute(kFrame);
            Person.UpdateModel(kFrame);
        }
    };

    // Who is not led does not hear it, and the script goes on.
    Person.DoForScript({ .m_Kind = ActionKind::Look, .m_Yaw = kQuarter, .m_OnDone = OnDone });
    CHECK(DoneCount == 1);

    Person.SetScriptMode(true);
    Person.DoForScript({ .m_Kind = ActionKind::Look, .m_Yaw = kQuarter, .m_OnDone = OnDone });
    Run(0.25f);
    const CVector Half = Person.GetMatrix().GetColumn(2);
    CHECK(DoneCount == 1 && Half.m_X > 0.5f && Half.m_X < 0.9f);
    Run(0.5f);
    CHECK(DoneCount == 2 && Person.GetMatrix().GetColumn(2).m_X > 0.999f);

    // Two metres at one metre a second: the script waits for four seconds, then puts them there.
    Person.DoForScript({ .m_Kind = ActionKind::Seek, .m_Goal = { 0.0f, 0.0f, 2.0f }, .m_OnDone = OnDone });
    Run(3.5f);
    CHECK(DoneCount == 2 && Person.GetPosition().m_Z == 0.0f);
    Run(1.0f);
    CHECK(DoneCount == 3 && Person.GetPosition().m_Z == 2.0f);
    Run(1.0f);
    CHECK(DoneCount == 3);

    // Somebody talks: who is led leaves it to the script's state, which then does no more of what it did.
    const int32_t NoMotion = tp::mot::MotionPackages::kNoMotion;
    Person.DoForScript({ .m_Kind = ActionKind::Look, .m_Yaw = 0.0f, .m_OnDone = OnDone });
    Person.HandleMessage({ ActorMessage::kTalksWith, &Person });
    Run(2.0f);
    CHECK(DoneCount == 3 && Person.GetSteering().GetCurrent() == nullptr);

    Person.SetScriptMode(false);
    CHECK(!Person.HandleStateMessage({ .m_Number = StateMessage::kScriptStay }));

    // Who is not led lives on. Without motions nobody counts as standing, and then a talk leaves it to their state how they move.
    CHECK(!Person.HandleStateMessage({ .m_Number = StateMessage::kTalkMotion, .m_pDetails = &NoMotion }));
    Run(2.0f * kFrame);
    const auto* const pLiving = Person.GetSteering().GetCurrent();
    Person.HandleMessage({ ActorMessage::kTalksWith, &Person, 1 });
    Run(kFrame);
    CHECK(pLiving != nullptr && Person.GetSteering().GetCurrent() == pLiving);
    CHECK(Person.GetHeadLook().IsLed());
    Person.HandleMessage({ ActorMessage::kTalkIsOver, &Person });
    CHECK(Person.GetHeadLook().GetLast() == &Person && Person.GetHeadLook().IsLed());
    Person.HandleMessage({ ActorMessage::kTalkEnds });
    CHECK(Person.GetHeadLook().GetLast() == &Person && !Person.GetHeadLook().IsLed());
    Run(kFrame);
    CHECK(Person.GetSteering().GetCurrent() == pLiving);

    // Spoken to from behind they turn round first, half a circle a second, and the game waits as long. The talk itself is not there here.
    // Afterwards they would turn back, but here they look that way at home.
    CScriptMan& Scripts = CScriptMan::GetInstance();
    auto& Other = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    const CVector Before = Person.GetMatrix().GetColumn(2);
    Person.SetHomeYaw(std::atan2(-Before.m_X, -Before.m_Z));
    tp::K_MATH::CMatrix Behind;
    Behind.SetColumn(tp::K_MATH::kTranslationColumn, Person.GetPosition() - Before * 5.0f);
    Other.SetMatrix(Behind);
    Person.SpeakTo(Other, CActorHumanNpc::kNoTalk);
    Run(0.5f);
    CHECK((Scripts.GetPause() & CScriptMan::Pause_Timers) != 0 && tp::K_MATH::DotProduct(Person.GetMatrix().GetColumn(2), Before) > -0.9f);
    Run(1.0f);
    CHECK((Scripts.GetPause() & CScriptMan::Pause_Timers) == 0 && tp::K_MATH::DotProduct(Person.GetMatrix().GetColumn(2), Before) < -0.99f);

    // Who sits stays as they are.
    Behind.SetColumn(tp::K_MATH::kTranslationColumn, Person.GetPosition() + Before * 5.0f);
    Other.SetMatrix(Behind);
    Person.SetTurnsToTalk(false);
    Person.SpeakTo(Other, CActorHumanNpc::kNoTalk);
    Run(1.0f);
    CHECK((Scripts.GetPause() & CScriptMan::Pause_Timers) == 0 && tp::K_MATH::DotProduct(Person.GetMatrix().GetColumn(2), Before) < -0.99f);

    CHECK(CRunner::StepAngle(3.0f, -3.0f, 0.1f) > 3.05f && CRunner::StepAngle(0.1f, -0.1f, 0.5f) == -0.1f);
    Actors.DeleteAll();
}

/** @brief What people do by themselves, as far as it goes without a map: where to, and that they look home again. */
static void TestLives(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr float kQuarter = std::numbers::pi_v<float> / 2.0f;

    // Two points in one number, and from the one to the other.
    LifePlan Plan = { .m_Kind = LifePlan::Kind::GoesBetween, .m_Place = 712 };
    const uint32_t First = Plan.GetGoal();
    CHECK((First == 7 || First == 12) && Plan.GetGoal() == First);
    Plan.TurnRound();
    CHECK(Plan.GetGoal() == (First == 7 ? 12u : 7u));
    Plan.TurnRound();
    CHECK(Plan.GetGoal() == First);

    ActorMan& Actors = ActorMan::GetInstance();
    auto& Person = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    Person.GetRunner().SetSpeeds({ 1.0f, 4.0f, std::numbers::pi_v<float>, 0.0f });

    const auto Run = [&Person](float Seconds)
    {
        for (float Time = 0.0f; Time < Seconds; Time += kFrame)
        {
            Person.Execute(kFrame);
            Person.UpdateModel(kFrame);
        }
    };

    const auto LooksTo = [&Person](float X, float Z)
    {
        const CVector Ahead = Person.GetMatrix().GetColumn(2);
        return std::fabs(Ahead.m_X - X) < 0.001f && std::fabs(Ahead.m_Z - Z) < 0.001f;
    };

    // Half a second for a quarter turn. Without a net, a plan to walk between two of its points ends in staying.
    Person.Live({ .m_Kind = LifePlan::Kind::GoesBetween, .m_Place = 712, .m_Yaw = kQuarter });
    Run(0.25f);
    CHECK(!LooksTo(1.0f, 0.0f) && Person.GetPlan().m_Kind == LifePlan::Kind::Stays);
    Run(1.0f);
    CHECK(LooksTo(1.0f, 0.0f));

    // Who sits does not turn step by step.
    Person.SetTurnsToTalk(false);
    Person.SetHomeYaw(-kQuarter);
    Run(2.0f * kFrame);
    CHECK(LooksTo(-1.0f, 0.0f));
    Person.SetTurnsToTalk(true);

    // A script turns them, and when it lets go they turn back.
    Person.SetScriptMode(true);
    CHECK(Person.IsLed());
    Person.DoForScript({ .m_Kind = snow::ScriptAction::Kind::Look, .m_Yaw = 0.0f });
    Run(1.0f);
    CHECK(LooksTo(0.0f, 1.0f));
    Person.SetScriptMode(false);
    CHECK(!Person.IsLed());
    Run(1.0f);
    CHECK(LooksTo(-1.0f, 0.0f));

    Actors.DeleteAll();
}

/** @brief A command about people and enemies, with numbers. */
static void CallPeopleCommand(std::string_view Name, std::initializer_list<double> Numbers)
{
    const std::span<const ScriptCommand> Commands = GetPeopleCommands();
    const auto Found = std::find_if(Commands.begin(), Commands.end(), [Name](const ScriptCommand& Entry) { return Entry.m_pName == Name; });
    ScriptCall Call;
    CHECK(Found != Commands.end());

    for (const double Number : Numbers)
    {
        Call.m_Arguments.m_Values[Call.m_Arguments.m_Count++].SetNumber(Number);
    }

    if (Found != Commands.end())
    {
        Found->m_pFunction(Call);
    }
}

/** @brief A script leads those with its own number, the first one or all, and waits for the life of one. */
static void TestLeadingActors(void)
{
    static constexpr int32_t kNumber = 5;

    ActorMan& Actors = ActorMan::GetInstance();
    ScriptActors& Known = ScriptActors::GetInstance();
    Known.Clear();
    auto& One = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    auto& Two = static_cast<CActorHumanNpc&>(*Actors.Create(ActorMan::ClassNumber::HumanNpc, {}));
    Known.Add(One, kNumber);
    Known.Add(Two, kNumber);

    CallPeopleCommand("_StartActorScriptMode", { kNumber });
    CHECK(One.IsLed() && !Two.IsLed());
    CallPeopleCommand("_StartActorScriptModeGroupAll", { kNumber });
    CHECK(One.IsLed() && Two.IsLed());
    CallPeopleCommand("_EndActorScriptMode", { kNumber });
    CHECK(!One.IsLed() && Two.IsLed());
    CallPeopleCommand("_EndActorScriptModeGroupAll", { kNumber });
    CHECK(!One.IsLed() && !Two.IsLed());

    // What it can be told besides: to change what it wears or holds, and that somebody speaks to it.
    static constexpr int32_t kShowsParts = 204;
    static constexpr int32_t kHidesParts = 205;
    static constexpr int32_t kIsUsed = 206;
    One.HandleScriptMessage(kHidesParts, 0);
    One.HandleScriptMessage(kShowsParts, 2);
    CHECK(!One.GetShownParts().at(0) && One.GetShownParts().at(2) && Two.GetShownParts().empty());
    One.HandleScriptMessage(kIsUsed, 0);
    CHECK(One.TakeSpokenTo() && !Two.TakeSpokenTo());

    // A shade obeys in the same breath, else what it shall do next would be lost.
    static constexpr int32_t kShade = 7;
    auto& Shade = static_cast<CActorMachomanLeader&>(*Actors.Create(ActorMan::ClassNumber::MachomanLeader, {}));
    Shade.Begin();
    Known.Add(Shade, kShade);
    CallPeopleCommand("_StartActorScriptMode", { kShade });
    CHECK(Shade.IsLed() && Shade.HandleStateMessage({ .m_Number = StateMessage::kStandMotion, .m_pDetails = &kShade }));
    CallPeopleCommand("_SetActorScriptActionSeek", { kShade, 0.0, 0.0, 5.0, 1.0 });
    CHECK(!Shade.GetSteering().IsDone());

    // Without numbers all of a life is there. Half of one is not below a half, but at most a half.
    CHECK(One.GetLifeShare() == 1.0f);
    One.GetNumbers().SetMaxLife(200);
    One.GetNumbers().SetLife(100);
    CHECK(One.GetLifeShare() == 0.5f);

    using Comparison = Callbacks::Comparison;
    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    const Callbacks::Frame Frame;
    const auto Add = [&Waiting, &Frame](const char* pName, int32_t Id, int32_t Number, Comparison How)
    { Waiting.Add(pName, Id, Kind::ActorLife, Mode::Once, { 0.0f, static_cast<float>(Number), static_cast<float>(How), 0.5f }, Frame); };
    Add("below", 1, kNumber, Comparison::Below);
    Add("at most", 2, kNumber, Comparison::AtMost);
    Add("nobody", 3, kNumber + 1, Comparison::AtMost);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "at most ");
    One.GetNumbers().SetLife(99);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "below ");

    Waiting.Clear();
    Known.Clear();
    Actors.DeleteAll();
}

/** @brief A row of flags of the story: all of them, some, or none. */
static void TestFlagRows(void)
{
    static constexpr int32_t kFirst = 100;
    static constexpr int32_t kLast = 103;

    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();

    const auto Ask = [](void)
    {
        ScriptCall Made;
        Made.m_Arguments.Add(kFirst);
        Made.m_Arguments.Add(kLast);

        for (const ScriptCommand& Command : GetProgressCommands())
        {
            if (strcmp(Command.m_pName, "_IsGameFlags") == 0)
            {
                Command.m_pFunction(Made);
            }
        }

        return Made.m_Answers[0].m_Int;
    };

    CHECK(Ask() == 0);
    Progress.SetFlag(GameProgress::Set::Game, kLast + 1, true);
    CHECK(Ask() == 0);
    Progress.SetFlag(GameProgress::Set::Game, kLast, true);
    CHECK(Ask() == -1);

    for (int32_t Flag = kFirst; Flag <= kLast; ++Flag)
    {
        Progress.SetFlag(GameProgress::Set::Game, Flag, true);
    }

    CHECK(Ask() == 1);
    Progress.StartNewGame();
}

/** @brief A script waits until the player has so many of a thing, or fewer than that. */
static void TestItemCountCallbacks(void)
{
    static constexpr int32_t kThing = 167;
    static constexpr int32_t kOther = 3;

    using Comparison = Callbacks::Comparison;
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.StartNewGame();
    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    const Callbacks::Frame Frame;
    const auto Add = [&Waiting, &Frame](const char* pName, int32_t Id, Mode Repeat, float Count, Comparison How)
    { Waiting.Add(pName, Id, Kind::ItemCount, Repeat, { static_cast<float>(kThing), Count, static_cast<float>(How) }, Frame); };
    Add("three", 1, Mode::Once, 3.0f, Comparison::Equal);
    Add("two or more", 2, Mode::Once, 2.0f, Comparison::AtLeast);

    Progress.SetItemCount(kOther, 3);
    Progress.SetItemCount(kThing, 1);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting).empty());

    Progress.SetItemCount(kThing, 2);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "two or more ");

    Progress.SetItemCount(kThing, 3);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "three " && Waiting.GetCount() == 0);

    Add("lost one", 3, Mode::Once, 3.0f, Comparison::Below);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting).empty());
    Progress.SetItemCount(kThing, 2);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "lost one ");

    Waiting.Clear();
    Progress.StartNewGame();
}

/** @brief Things, weapons, keys and money, as scripts give and count them. */
static void TestThings(void)
{
    static constexpr int32_t kNone = -1000; // for a command without an answer

    const auto Call = [](std::string_view Name, std::initializer_list<int32_t> Arguments)
    {
        ScriptCall Made;

        for (const int32_t Argument : Arguments)
        {
            Made.m_Arguments.Add(Argument);
        }

        for (const std::span<const ScriptCommand> Commands : { GetProgressCommands(), GetPlayerCommands(), GetSavingCommands() })
        {
            for (const ScriptCommand& Command : Commands)
            {
                if (Command.m_pName == Name && Command.m_pFunction != nullptr)
                {
                    Command.m_pFunction(Made);
                    return Made.m_Answers.m_Count > 0 ? Made.m_Answers.m_Values[0].GetInt() : kNone;
                }
            }
        }

        return kNone - 1;
    };

    GameProgress& Progress = GameProgress::GetInstance();
    const GameSaveData& Data = Progress.GetData();
    Progress.StartNewGame();

    // A weapon is there at one level only, whatever number is asked for.
    CHECK(Call("_GetItemNum", { 1020 }) == 0);
    Call("_SetItemNum", { 1020, 1 });
    CHECK(Call("_GetItemNum", { 1020 }) == 1 && Call("_GetItemNum", { 1120 }) == 0 && Data.m_WeaponLevels[20] == 0);
    Call("_AddItemNum", { 1220, 1 });
    CHECK(Call("_GetItemNum", { 1220 }) == 1 && Call("_GetItemNum", { 1020 }) == 0 && Data.m_WeaponLevels[20] == 2);
    Call("_AddItemNum", { 1020, -1 });
    CHECK(Data.m_WeaponLevels[20] == 2);
    Call("_AddItemNum", { 1220, -1 });
    CHECK(Data.m_WeaponLevels[20] == -1);

    // The one in hand stays.
    CHECK(Call("_GetEquipWeaponItemId", {}) == 1000);
    Call("_SetItemNum", { 1000, 0 });
    CHECK(Data.m_WeaponLevels[0] == 0);
    Call("_SetItemNum", { 1013, 0 });
    CHECK(Data.m_WeaponLevels[13] == -1);

    // The keys remember their order, and one that is there stays as it is.
    Call("_SetHaveCastleKey", { 3 });
    Call("_SetHaveCastleKey", { 0 });
    Call("_SetHaveCastleKey", { 3 });
    Call("_SetHaveCastleKey", { 5 });
    CHECK(Data.m_Fragments[3] == 0 && Data.m_Fragments[0] == 1 && Data.m_Fragments[1] == -1);
    Call("_ResetCastleKey", {});
    CHECK(Data.m_Fragments[3] == -1 && Data.m_Fragments[0] == -1);

    Call("_SetMoney", { 12000000 });
    CHECK(Data.m_Money == 9999999);
    Call("_SetMoney", { -1 });
    CHECK(Data.m_Money == 0);
    CHECK(Call("_GetPlayerLevel", {}) == -1); // there is nobody
    Progress.StartNewGame();

    // The endings are for all save files; a number that is none changes nothing.
    CHECK(Call("_IsClearDScenario", {}) == 0 && Call("_IsClearEScenario", {}) == 0);
    Call("_SetClearScenario", { 3 });
    Call("_SetClearScenario", { 6 });
    CHECK(Call("_IsClearDScenario", {}) == 1 && Call("_IsClearEScenario", {}) == 0);
    CHECK(GameSaveDataManager::GetInstance().GetSystemData()->m_Endings == 8);
    CScriptMan::GetInstance().SetSettings({});
}

/** @brief What the player's hands and feet do, where the camera is, and the switch for all places. */
static void TestPlayerCallbacks(void)
{
    using Walk = Callbacks::Walk;

    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    Callbacks::Frame Frame;
    Frame.m_DeltaSeconds = 0.25f;
    Frame.m_bHasPlayer = true;
    const auto Go = [&Waiting, &Frame](void)
    {
        Waiting.Update(Frame);

        return TakeAll(Waiting);
    };

    // To stand for half a second, and to run: whoever stops in between begins again.
    Waiting.Add("stood", 1, Kind::PlayerMoves, Mode::Once, { 0.0f, 0.5f }, Frame);
    Waiting.Add("ran", 2, Kind::PlayerMoves, Mode::Once, { 3.0f, 0.5f }, Frame);
    Waiting.Add("moved", 3, Kind::PlayerMoves, Mode::Once, { 1.0f, 0.75f }, Frame);
    Frame.m_PlayerWalk = Walk::Stands;
    CHECK(Go().empty());
    Frame.m_PlayerWalk = Walk::Runs;
    CHECK(Go().empty() && Go().empty() && Go() == "ran ");
    Frame.m_PlayerWalk = Walk::Dashes;
    CHECK(Go() == "moved ");
    Frame.m_PlayerWalk = Walk::Stands;
    CHECK(Go().empty() && Go().empty() && Go() == "stood ");

    // A button that goes down, and one that is held; another one is no answer.
    Waiting.Add("yes", 1, Kind::PadInput, Mode::Always, { 2.0f, 1.0f }, Frame);
    Waiting.Add("holds no", 2, Kind::PadInput, Mode::Always, { 3.0f, 0.0f }, Frame);
    Waiting.Add("anything", 3, Kind::PadInput, Mode::Once, { 0.0f, 1.0f }, Frame);
    Frame.m_Decide = BUTTON_HELD;
    CHECK(Go().empty());
    Frame.m_Decide = BUTTON_PRESSED | BUTTON_HELD;
    CHECK(Go() == "yes ");
    Frame.m_Decide = 0;
    Frame.m_Cancel = BUTTON_HELD;
    CHECK(Go() == "holds no ");
    Frame.m_Cancel = 0;
    Frame.m_bHasAnyButton = true;
    CHECK(Go() == "anything " && Go().empty());
    Waiting.Clear();

    // The player's own life has no number.
    Waiting.Add("weak", 1, Kind::ActorLife, Mode::Once, { 0.0f, -1.0f, static_cast<float>(Callbacks::Comparison::AtMost), 0.5f }, Frame);
    Frame.m_PlayerLifeShare = 0.6f;
    CHECK(Go().empty());
    Frame.m_PlayerLifeShare = 0.5f;
    CHECK(Go() == "weak ");

    // The camera comes into a place, not the player; and with the switch off nobody does.
    Waiting.AddLevelArea({ 5, false, false, {}, {}, { 1.0f, 1.0f, 1.0f } });
    Frame.m_Player = { 9.0f, 0.0f, 0.0f };
    Frame.m_PlayerBefore = Frame.m_Player;
    Frame.m_Camera = { 9.0f, 0.0f, 0.0f };
    Waiting.Add("camera", 1, Kind::CameraEntersArea, Mode::Always, { 5.0f }, Frame);
    Waiting.Add("player", 2, Kind::EnterArea, Mode::Always, { 5.0f }, Frame);
    CHECK(Go().empty());
    Frame.m_Camera = {};
    CHECK(Go() == "camera " && Go().empty());
    Waiting.SetAreasCount(false);
    Frame.m_Player = {};
    CHECK(Go().empty());
    Waiting.SetAreasCount(true);
    CHECK(Go() == "player ");
    Waiting.Clear();
}

/** @brief A script hears of everybody of a class whom the player beats, and of no others. */
static void TestKillCallbacks(void)
{
    static constexpr int32_t kSheep = 143;
    static constexpr int32_t kOther = 17;

    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    Waiting.AddKillCallback(kSheep, "count it");
    Waiting.AddKillCallback(kSheep, "and this");

    Waiting.AnnounceKill(kOther);
    CHECK(TakeAll(Waiting).empty());

    // It goes on waiting, unlike most others.
    Waiting.AnnounceKill(kSheep);
    CHECK(TakeAll(Waiting) == "count it and this ");
    Waiting.AnnounceKill(kSheep);
    CHECK(TakeAll(Waiting) == "count it and this ");

    Waiting.RemoveKillCallback(kOther);
    Waiting.AnnounceKill(kSheep);
    CHECK(TakeAll(Waiting) == "count it and this ");
    Waiting.RemoveKillCallback(kSheep);
    Waiting.AnnounceKill(kSheep);
    CHECK(TakeAll(Waiting).empty());

    Waiting.AddKillCallback(kSheep, "count it");
    Waiting.Clear();
    Waiting.AnnounceKill(kSheep);
    CHECK(TakeAll(Waiting).empty());
}

/** @brief A script hears when somebody comes near to somebody else, and when they go away. */
static void TestActorRanges(void)
{
    ActorMan& Actors = ActorMan::GetInstance();
    ActorRanges& Ranges = ActorRanges::GetInstance();
    Callbacks& Waiting = Callbacks::GetInstance();
    Ranges.Clear();
    Waiting.Clear();

    CActor& Whose = *Actors.Create(ActorMan::ClassNumber::HumanNpc, {});
    CActor& Other = *Actors.Create(ActorMan::ClassNumber::HumanNpc, {});
    const auto GoTo = [&Ranges, &Other](float Distance)
    {
        Other.SetPosition({ Distance, 0.0f, 0.0f });
        Ranges.Update();
    };

    // The first look only remembers where they are; a distance below 0 never counts.
    CHECK(Ranges.Add(Whose, Other, { { { 3.0f, "near" }, { -1.0f, "never" } } }));
    GoTo(2.0f);
    CHECK(TakeAll(Waiting).empty());
    GoTo(3.5f);
    CHECK(TakeAll(Waiting) == "near ");
    GoTo(3.6f);
    CHECK(TakeAll(Waiting).empty());
    GoTo(3.0f);
    CHECK(TakeAll(Waiting) == "near ");

    // Two distances are two questions.
    Ranges.Remove(Other);
    CHECK(Ranges.GetCount() == 1);
    Ranges.Remove(Whose);
    CHECK(Ranges.GetCount() == 0 && Ranges.Add(Whose, Other, { { { 3.0f, "near" }, { 10.0f, "far" } } }));
    GoTo(5.0f);
    GoTo(20.0f);
    CHECK(TakeAll(Waiting) == "far ");
    GoTo(1.0f);
    CHECK(TakeAll(Waiting) == "near far ");

    // There is room for eight, and who is gone takes theirs along.
    while (Ranges.GetCount() < ActorRanges::kPairs)
    {
        CHECK(Ranges.Add(Whose, Other, {}));
    }

    CHECK(!Ranges.Add(Whose, Other, {}));
    Actors.Remove(Other, true);
    Ranges.Update();
    CHECK(Ranges.GetCount() == 0);

    Actors.Remove(Whose, true);
    Waiting.Clear();
}

/** @brief Where the player has to go: a place or somebody, one for each quest. */
static void TestDestinations(void)
{
    static constexpr int32_t kQuest = 7;
    static constexpr tp::K_MATH::CVector kPlace = { 1.0f, 2.0f, 3.0f };
    static constexpr tp::K_MATH::CVector kOther = { 4.0f, 5.0f, 6.0f };

    const auto IsAt = [](int32_t Quest, const tp::K_MATH::CVector& Place)
    {
        const std::optional<tp::K_MATH::CVector> Found = Destinations::GetInstance().Find(Quest);

        return Found.has_value() && tp::K_MATH::GetLength(*Found - Place) < 0.001f;
    };

    Destinations& All = Destinations::GetInstance();
    All.Clear();
    CHECK(!All.Find(Destinations::kStory).has_value());

    All.Set(Destinations::kStory, kPlace);
    All.Set(kQuest, kOther);
    CHECK(IsAt(Destinations::kStory, kPlace) && IsAt(kQuest, kOther));

    // Another place of the same quest comes instead.
    All.Set(kQuest, kPlace);
    All.Reset(Destinations::kStory);
    CHECK(!All.Find(Destinations::kStory).has_value() && IsAt(kQuest, kPlace));

    // Somebody takes the mark along, and when they are gone there is none.
    CActor& Whom = *ActorMan::GetInstance().Create(ActorMan::ClassNumber::HumanNpc, {});
    All.Set(kQuest, Whom);
    CHECK(IsAt(kQuest, Whom.GetWaist()));
    Whom.SetPosition(kOther);
    CHECK(IsAt(kQuest, Whom.GetWaist()) && !IsAt(kQuest, kPlace));
    ActorMan::GetInstance().Remove(Whom, true);
    CHECK(!All.Find(kQuest).has_value());

    All.Clear();
}

/** @brief A script waits until enough of a group are dead. */
static void TestGroupCallbacks(void)
{
    static constexpr int32_t kFirst = 5;
    static constexpr int32_t kLast = 6;

    ActorMan& Actors = ActorMan::GetInstance();
    ScriptActors& Known = ScriptActors::GetInstance();
    Known.Clear();
    Callbacks& Waiting = Callbacks::GetInstance();
    Waiting.Clear();
    const Callbacks::Frame Frame;

    CActor& One = *Actors.Create(ActorMan::ClassNumber::HumanNpc, {});
    CActor& Two = *Actors.Create(ActorMan::ClassNumber::HumanNpc, {});
    CActor& Three = *Actors.Create(ActorMan::ClassNumber::HumanNpc, {});
    Known.Add(One, kFirst);
    Known.Add(Two, kFirst);
    Known.Add(Three, kLast);
    CHECK(Known.Count(kFirst) == 2 && Known.Count(kLast) == 1 && Known.Count(ScriptActors::kNone) == 0);

    Waiting.Add("one left", 1, Kind::ActorsDead, Mode::Once, { 0.0f, kFirst, 1.0f }, Frame);
    Waiting.Add("none left", 2, Kind::ActorsDead, Mode::Once, { 0.0f, kFirst, 0.0f }, Frame);
    Waiting.Add("all gone", 3, Kind::GroupsDead, Mode::Once, { 0.0f, kFirst, kLast, 0.0f }, Frame);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting).empty());

    One.Die();
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "one left ");

    Known.Forget(Two);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "none left " && Known.Find(kFirst) == &One);

    Known.Remove(kLast);
    Waiting.Update(Frame);
    CHECK(TakeAll(Waiting) == "all gone ");

    Known.Clear();
    Actors.DeleteAll();
}

static void TestSceneNames(void)
{
    using Part = ScriptScenes::Kind;

    const auto Door = ScriptScenes::ReadName("Actor_GATE001-HALL-A_601");
    CHECK(Door.m_What == Part::Actor && Door.m_Text == "GATE001-HALL-A" && Door.m_Number == 601);

    const auto Effect = ScriptScenes::ReadName("effect_12_3");
    CHECK(Effect.m_What == Part::Effect && Effect.m_Text == "12" && Effect.m_Number == 3);
    CHECK(ScriptScenes::ReadName("null_1").m_What == Part::None && ScriptScenes::ReadName("actor").m_What == Part::None);
    CHECK(ScriptScenes::ReadName("light_7").m_Text == "7" && ScriptScenes::ReadName("light_7").m_Number == 7);
}

/** @brief Who leaves the game in a menu wants the program closed, whatever the scripts do about it afterwards. */
static void TestLeaving(void)
{
    using Part = CScriptMan::NextPart;

    CScriptMan& Scripts = CScriptMan::GetInstance();
    Scripts.SetNextPart(Part::Title);
    CHECK(!Scripts.IsQuitWanted());

    Scripts.SetNextPart(Part::End);
    Scripts.SetNextPart(Part::None); // the script above all others has read it
    CHECK(Scripts.IsQuitWanted());
}

/** @brief Scripts put a camera somewhere, change to it and back; the way there goes by what both look at. */
static void TestCameraCommands(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr float kEpsilon = 1e-3f;

    class Standing final : public CCamera
    {
    public:
        Standing(void) { m_FieldOfView = 1.0f; }
        void Calculate(bool, float) override { m_Matrix = MakeOrbit({ 0.0f, 0.0f, 10.0f }, 0.0f, 0.0f, 0.0f, 10.0f); }
        tp::K_MATH::CVector GetTarget(void) const noexcept override { return { 0.0f, 0.0f, 10.0f }; }
        float GetDistance(void) const noexcept override { return 10.0f; }
    };

    const auto Call = [](std::string_view Name, std::initializer_list<float> Arguments)
    {
        ScriptCall Made;

        for (const float Argument : Arguments)
        {
            Made.m_Arguments.Add(Argument);
        }

        for (const std::span<const ScriptCommand> Commands : { GetCameraCommands(), GetLookCommands() })
        {
            for (const ScriptCommand& Command : Commands)
            {
                if (Command.m_pName == Name && Command.m_pFunction != nullptr)
                {
                    Command.m_pFunction(Made);
                    return true;
                }
            }
        }

        return false;
    };

    const auto IsNear = [](const tp::K_MATH::CVector& Left, const tp::K_MATH::CVector& Right)
    { return tp::K_MATH::GetLength(Left - Right) < kEpsilon; };

    CameraManager& Cameras = CameraManager::GetInstance();
    CFixPositionCamera& Fixed = CFixPositionCamera::GetInstance();
    Standing First;
    Cameras.Add(First);
    Cameras.SetActive(First);
    Cameras.Update(kSeconds);
    CHECK(IsNear(Cameras.GetState().m_Eye, {}) && IsNear(Cameras.GetState().m_Forward, { 0.0f, 0.0f, 1.0f }));

    // Follows in part: ten metres along the line and three beside it, of which half, and a quarter of the way up.
    const tp::K_MATH::CVector InPart =
        CFixPositionCamera::FindTargetInPart({}, { 3.0f, 4.0f, 10.0f }, { 0.0f, 0.0f, 20.0f }, { 0.0f, 0.25f, 0.5f });
    const float OnGround = std::sqrt(3.0f * 3.0f + 10.0f * 10.0f);
    CHECK(IsNear(InPart, { 0.0f, 1.0f, 0.5f * OnGround }));
    CHECK(IsNear(CFixPositionCamera::FindTargetInPart({}, { 3.0f, 4.0f, 10.0f }, { 1.0f, 9.0f, 20.0f }, {}), { 1.0f, 0.0f, 20.0f }));

    // It goes from one place to another, looking ahead, and sees more on the way: in the middle of the time it is in the middle of all.
    CFixPositionCamera Going;
    Going.SetPlace({ 0.0f, 0.0f, 0.0f });
    Going.LookAlong({ 0.0f, 0.0f, 1.0f });
    Going.SetFieldOfView(0.5f, 0.0f);
    Going.Calculate(true, kSeconds);
    CHECK(IsNear(Going.GetTarget(), { 0.0f, 0.0f, 5.0f }));
    Going.SetPlace({ 0.0f, 4.0f, 0.0f }, 2.0f);
    Going.LookAlong({ 0.0f, 0.0f, 1.0f }, 2.0f);
    Going.SetFieldOfView(0.7f, 2.0f);
    Going.Calculate(true, 1.0f);
    CHECK(IsNear(Going.GetTarget(), { 0.0f, 2.0f, 5.0f }) && std::fabs(Going.GetFieldOfView() - 0.6f) < kEpsilon);
    Going.Calculate(true, 1.5f);
    CHECK(IsNear(Going.GetTarget(), { 0.0f, 4.0f, 5.0f }) && std::fabs(Going.GetFieldOfView() - 0.7f) < kEpsilon);

    // Ten metres to the side, at the same place: nothing is to be seen of it before the change.
    CHECK(Call("_SetFixedCamera", { -10.0f, 0.0f, 10.0f, 0.0f, 0.0f, 10.0f }));
    Cameras.Update(kSeconds);
    CHECK(Cameras.IsActive(First) && IsNear(Cameras.GetState().m_Eye, {}));
    CHECK(Call("_ChangeCamera", { 1.0f, 2.0f, 0.0f }) && Cameras.IsActive(Fixed));

    // On the way it stays ten metres from what both look at. The other kind goes straight.
    for (int32_t Frame = 0; Frame < 60; ++Frame)
    {
        Cameras.Update(kSeconds);
    }

    const tp::K_MATH::CVector Middle = Cameras.GetState().m_Eye;
    CHECK(Middle.m_X < -1.0f && Middle.m_X > -9.0f);
    CHECK(std::fabs(tp::K_MATH::GetLength(Middle - tp::K_MATH::CVector{ 0.0f, 0.0f, 10.0f }) - 10.0f) < kEpsilon);

    for (int32_t Frame = 0; Frame < 180; ++Frame)
    {
        Cameras.Update(kSeconds);
    }

    CHECK(IsNear(Cameras.GetState().m_Eye, { -10.0f, 0.0f, 10.0f }) && IsNear(Cameras.GetState().m_Forward, { 1.0f, 0.0f, 0.0f }));

    Cameras.SetActive(First, 1.0f, CameraBlend::FromPicture);

    for (int32_t Frame = 0; Frame < 30; ++Frame)
    {
        Cameras.Update(kSeconds);
    }

    const tp::K_MATH::CVector Half = Cameras.GetState().m_Eye;
    CHECK(Half.m_X < -1.0f && std::fabs(Half.m_Z + Half.m_X) < kEpsilon);

    // A script's own camera goes from one place to another: in the middle of the time it is in the middle, and it stays at the end.
    CScriptCamera& Led = CScriptCamera::GetInstance();
    CHECK(Call("_SetScriptCameraStart", { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, 0.0f }));
    CHECK(Call("_SetScriptCameraEnd", { 4.0f, 0.0f, 0.0f, 4.0f, 0.0f, 10.0f, 0.0f }));
    CHECK(Call("_SetScriptCameraStatus", { 45.0f }) && Call("_ChangeCamera", { 2.0f, 0.0f, 0.0f }) && Cameras.IsActive(Led));
    CHECK(Call("_StartScriptCamera", { 2.0f }));

    const auto UpdateLed = [&Cameras](int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Cameras.Update(kSeconds);
        }

        return Cameras.GetState().m_Eye;
    };

    CHECK(IsNear(UpdateLed(1), {}) && std::fabs(Cameras.GetState().m_VerticalFieldOfView - std::numbers::pi_v<float> / 4.0f) < kEpsilon);
    CHECK(IsNear(UpdateLed(60), { 2.0f, 0.0f, 0.0f }) && IsNear(Cameras.GetState().m_Forward, { 0.0f, 0.0f, 1.0f }));
    CHECK(IsNear(UpdateLed(90), { 4.0f, 0.0f, 0.0f }));

    // With a slow start and a slow end it needs as long, and is half way in the middle, too.
    CHECK(Call("_StartScriptCameraEasing", { 2.0f, 0.5f, 0.5f }));
    CHECK(UpdateLed(16).m_X < 0.3f && std::fabs(UpdateLed(45).m_X - 2.0f) < 0.1f && UpdateLed(50).m_X < 4.0f);
    CHECK(IsNear(UpdateLed(30), { 4.0f, 0.0f, 0.0f }));

    // Round a place, a quarter of a turn: the angles say where it looks.
    CHECK(Call("_SetScriptCameraCircular", { 1.0f, 2.0f, 3.0f, 5.0f, 0.0f, 90.0f, 0.0f, 0.0f }) && Call("_StartScriptCamera", { 1.0f }));
    CHECK(IsNear(UpdateLed(1), { 1.0f, 2.0f, -2.0f }) && IsNear(Cameras.GetState().m_Forward, { 0.0f, 0.0f, 1.0f }));
    CHECK(IsNear(UpdateLed(90), { -4.0f, 2.0f, 3.0f }) && IsNear(Cameras.GetState().m_Forward, { 1.0f, 0.0f, 0.0f }));
    Cameras.Remove(Led);

    // Without seconds it is there at once.
    CHECK(Call("_ChangeCameraWithLerpParam", { 1.0f, 0.0f, 0.0f, 0.18f, 0.9f, 0.06f }) && Cameras.IsActive(Fixed));
    Cameras.Update(kSeconds);
    CHECK(IsNear(Cameras.GetState().m_Eye, { -10.0f, 0.0f, 10.0f }));

    // What looks at somebody is the one behind the player; without them it only comes.
    CHECK(Call("_SetLookAtCameraToWorld", { 1.0f, 2.0f, 3.0f }) && Call("_ChangeCamera", { 4.0f, 0.0f, 0.0f }));
    CHECK(Cameras.IsActive(CSnowCamera::GetInstance()));

    // There is no map, and so every row is the usual one, which is for the camera behind the player.
    CHECK(LevelCameras::GetInstance().GetStatus(3).m_Distance == 6.5f);
    CHECK(Call("_ChangeCameraStatus", { 3.0f, 0.0f, 0.0f }) && Cameras.IsActive(CSnowCamera::GetInstance()));

    // Nobody is there yet for whom these are.
    CHECK(Call("_SetPlayerDefaultStatus", {}) && Call("_PlayerRunDisable", {}) && Call("_StartUniqueActorScriptMode", { -1.0f }));

    Cameras.Remove(First);
    Cameras.Remove(Fixed);
    Cameras.Remove(CSnowCamera::GetInstance());
}

// ---- the programs of animals ---------------------------------------------------------------------------------------------------

static void AddWord(std::vector<uint8_t>& To, uint32_t Word)
{
    const auto* const pBytes = reinterpret_cast<const uint8_t*>(&Word);
    To.insert(To.end(), pBytes, pBytes + sizeof(Word));
}

static std::vector<uint8_t> MakePart(std::string_view Mark, const std::vector<uint8_t>& Content)
{
    std::vector<uint8_t> Part(Mark.begin(), Mark.end());
    AddWord(Part, static_cast<uint32_t>(Content.size()));
    Part.insert(Part.end(), Content.begin(), Content.end());

    return Part;
}

/** @brief A file with one program of our own: it waits a second, asks the game for a number, and keeps the double of it. */
static std::vector<uint8_t> MakeAnimalFile(void)
{
    static constexpr uint32_t kOne = std::bit_cast<uint32_t>(1.0f);
    static constexpr uint32_t kTwo = std::bit_cast<uint32_t>(2.0f);

    // An instruction is its number and, in the upper half, the length of what follows.
    static constexpr uint32_t kCode[] = {
        0x00040001, 0, 0x28,                 // the program itself: gives back 0
        0x00040001, kOne, 0x00080024, 23, 1, // Execute, at 12: the game's function 23 with 1
        0x00080024, 7, 0,                    // its function 7
        0x00040001, kTwo, 0x1A,              // times 2
        0x00040036, 0,                       // into the first value that lasts
        0x00040001, 0, 0x28,
    };
    static constexpr uint32_t kFunctions[] = { 0, 4, 0, 0, 0, 0, 14, 12, 0, 0 };
    static constexpr std::string_view kTexts("own\0%startup%\0Execute\0\0", 23);

    std::vector<uint8_t> Code;
    std::vector<uint8_t> Functions;
    std::vector<uint8_t> Entry;

    for (const uint32_t Word : kCode)
    {
        AddWord(Code, Word);
    }

    for (const uint32_t Word : kFunctions)
    {
        AddWord(Functions, Word);
    }

    std::vector<uint8_t> Parts = MakePart("sone", Code);
    const std::vector<uint8_t> Table = MakePart("smtb", Functions);
    Parts.insert(Parts.end(), Table.begin(), Table.end());

    std::vector<uint8_t> Texts(kTexts.begin(), kTexts.end());
    const std::vector<uint8_t> Whole = MakePart("prog", Parts);

    for (const uint32_t Word : { 0u, 0u, static_cast<uint32_t>(Texts.size()) })
    {
        AddWord(Entry, Word);
    }

    Texts.insert(Texts.end(), Whole.begin(), Whole.end());
    std::vector<uint8_t> All = MakePart("strd", Texts);
    const std::vector<uint8_t> Names = MakePart("sary", Entry);
    All.insert(All.end(), Names.begin(), Names.end());

    return MakePart("sall", All);
}

class AnimalMachine final : public TagScriptMachine
{
public:
    AnimalMachine(void) : TagScriptMachine(64, 32) {}

private:
    bool CallNative(uint32_t Number, std::span<const tagscript::Value> Arguments) override
    {
        if (Number == 23 && !Arguments.empty())
        {
            Wait(Arguments[0].GetFloat());
            return true;
        }

        Push(tagscript::Value(21.0f));

        return false;
    }
};

static void TestAnimalPrograms(void)
{
    const std::vector<uint8_t> File = MakeAnimalFile();
    const tagscript::Program Own = tagscript::Program::Find(File, "own");
    CHECK(Own.IsValid());
    CHECK(Own.FindFunction("Execute") == 1);
    CHECK(!tagscript::Program::Find(File, "other").IsValid());

    // The first step begins it, then it waits for a second.
    AnimalMachine Machine;
    Machine.Open(Own);
    Machine.Step(0.5f);
    Machine.Step(0.5f);
    CHECK(Machine.GetGlobal(0).GetFloat() == 0.0f);
    Machine.Step(0.75f);
    CHECK(Machine.GetGlobal(0).GetFloat() == 42.0f);
    CHECK(!Machine.HasFailed());

    // A file that is cut off does no harm.
    for (size_t Size = 0; Size < File.size(); ++Size)
    {
        AnimalMachine Broken;
        Broken.Open(tagscript::Program::Find(std::span<const uint8_t>(File).first(Size), "own"));
        Broken.Step(2.0f);
        Broken.Step(2.0f);
    }
}

/** @brief The function that runs, the one that was asked for and the one before that: natives 14 and 15 ask so. */
static void TestAnimalStates(void)
{
    const std::vector<uint8_t> File = MakeAnimalFile();
    AnimalMachine Machine;
    Machine.Open(tagscript::Program::Find(File, "own"));

    static constexpr int32_t kItself = 0;
    static constexpr int32_t kExecute = 1;

    CHECK(Machine.IsRunning(kExecute) && !Machine.IsRunning(kItself));
    CHECK(!Machine.HasRunBefore(kExecute) && !Machine.IsRunning(tagscript::Program::kNotFound));
    CHECK(!Machine.HasRunBefore(tagscript::Program::kNotFound));

    // It waits: what was asked for counts only from the next step on.
    Machine.Step(0.5f);
    Machine.Change(tagscript::Program::kNotFound, kItself, {});
    CHECK(Machine.IsRunning(kExecute));

    // That one ends at once by itself, and the next one is asked for.
    Machine.Step(0.5f);
    Machine.Change(tagscript::Program::kNotFound, kExecute, {});
    CHECK(Machine.IsRunning(kExecute) && Machine.HasRunBefore(kItself));
}

/** @brief What an animal does to follow a line: it turns no faster than it may, and comes to the line and past its end. */
static void TestAnimalWays(void)
{
    static constexpr float kFrame = 1.0f / 60.0f;
    static constexpr float kPi = std::numbers::pi_v<float>;
    static constexpr float kNear = 1.0e-4f;

    actor_state::State State;
    State.m_Kind = actor_state::Kind::MainMove;
    State.SetValue("psex", 10.0f);
    State.SetValue("psez", 0.0f);
    State.SetValue("aspd", 90.0f);
    State.SetValue("sped", 2.0f);
    CHECK(State.m_Way.m_To.m_X == 10.0f && State.m_Way.m_To.m_Z == 0.0f && State.m_Way.m_TurnRate == 90.0f);

    // Its goal is to the left. In the first frame it turns by a sixtieth of the 90 degrees.
    tp::K_MATH::CMatrix Place;
    Place = actor_state::StepAlong(Place, State.m_Way, kFrame);
    CHECK(std::fabs(GetAnglesYxz(Place).m_Y - kPi / 2.0f * kFrame) < kNear);
    CHECK(std::fabs(tp::K_MATH::GetLength(Place.GetColumn(tp::K_MATH::kTranslationColumn)) - 2.0f * kFrame) < kNear);
    CHECK(State.m_Way.m_TurnRadius > 0.0f);

    int32_t Frames = 1;

    for (; Frames < 1000 && State.GetValue("ised", Place) == 0.0f; ++Frames)
    {
        Place = actor_state::StepAlong(Place, State.m_Way, kFrame);
    }

    // Ten metres at two metres a second, and a little more for the curve.
    CHECK(Frames > 300 && Frames < 360);
    CHECK(std::fabs(Place.GetColumn(tp::K_MATH::kTranslationColumn).m_Z) < 0.1f);

    // Who only plays a motion has no line.
    State.m_Kind = actor_state::Kind::Reaction;
    CHECK(!State.GetValue("psex", Place) && State.GetValue("time", Place) == 0.0f && State.GetValue("iudp", Place) == 1.0f);

    // The angles are those that make the matrix.
    const tp::K_MATH::CVector Angles = { 0.4f, -2.0f, 0.3f };
    const tp::K_MATH::CVector Found =
        GetAnglesYxz(MakePlaceYxz({ 1.0f, 2.0f, 3.0f }, Angles));
    CHECK(tp::K_MATH::GetLength(Found - Angles) < kNear);
}

/** @brief A table with one sheet, whose cells are given row after row. */
static std::vector<uint8_t> MakeTable(std::string_view Name, uint32_t Columns, std::initializer_list<ScriptCell> Cells)
{
    ScriptTableHeader Header = {};
    std::copy(std::begin(ScriptTableHeader::kMagic), std::end(ScriptTableHeader::kMagic), Header.m_Magic);
    Header.m_AreasOffset = sizeof(Header);
    Header.m_SheetCount = 1;
    Header.m_SheetsOffset = sizeof(Header);

    ScriptSheet Sheet = {};
    std::copy(Name.begin(), Name.end(), Sheet.m_Name);
    Sheet.m_RowCount = static_cast<uint32_t>(Cells.size()) / Columns;
    Sheet.m_ColumnCount = Columns;
    Sheet.m_CellsOffset = sizeof(Header) + sizeof(Sheet);

    std::vector<uint8_t> File;
    const auto Append = [&File](const void* pData, size_t Size)
    {
        const auto* const pBytes = static_cast<const uint8_t*>(pData);
        File.insert(File.end(), pBytes, pBytes + Size);
    };
    Append(&Header, sizeof(Header));
    Append(&Sheet, sizeof(Sheet));
    Append(std::data(Cells), Cells.size() * sizeof(ScriptCell));

    return File;
}

/** @brief What the dead leave: the shares of the table, and with a higher rate the rare things more often. */
static void TestDrops(void)
{
    static constexpr uint32_t kColumns = 9;
    static constexpr int32_t kDraws = 20000;
    static constexpr float kNear = 0.02f;

    const auto Number = [](uint32_t Value) { return ScriptCell{ ScriptCell::Kind::Number, Value }; };
    const auto Share = [](float Value) { return ScriptCell{ ScriptCell::Kind::Float, std::bit_cast<uint32_t>(Value) }; };
    const ScriptCell None = { ScriptCell::Kind::Empty, 0 };

    const std::vector<uint8_t> File = MakeTable("item_drop_table", kColumns,
                                                { Number(0), None, None, None, None, None, None, None, None,                         //
                                                  Number(1), Number(5), Share(0.8f), Number(0), Share(0.2f), None, None, None, None, //
                                                  Number(2), Number(7), Share(0.1f), None, None, None, None, None, None });
    const ScriptTable Table(File);
    CHECK(Table.IsValid());

    const auto Count = [&Table](int32_t Row, int32_t Item, float Rate)
    {
        int32_t Found = 0;

        for (int32_t Draw = 0; Draw < kDraws; ++Draw)
        {
            Found += DropItems::Draw(Table, Row, Rate) == Item ? 1 : 0;
        }

        return static_cast<float>(Found) / static_cast<float>(kDraws);
    };

    CHECK(!DropItems::Draw(Table, 0, 1.0f) && !DropItems::Draw(Table, -1, 1.0f) && !DropItems::Draw(Table, 3, 1.0f));
    CHECK(std::fabs(Count(1, 5, 1.0f) - 0.8f) < kNear && std::fabs(Count(1, 0, 1.0f) - 0.2f) < kNear);
    CHECK(std::fabs(Count(2, 7, 1.0f) - 0.1f) < kNear && std::fabs(Count(2, 7, 2.0f) - 0.2f) < kNear);

    // Twice as often: the usual thing keeps its share, and the rare one has twice its own.
    CHECK(std::fabs(Count(1, 0, 2.0f) - 0.4f) < kNear && std::fabs(Count(1, 5, 2.0f) - 0.6f) < kNear);

    // What goes into the bag: no more than 99 of a kind.
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.SetItemCount(5, 97);
    CHECK(Progress.AddItem(5, 1) == 1 && Progress.AddItem(5, 3) == 1 && Progress.AddItem(5, 1) == 0);
    CHECK(Progress.GetItemCount(5) == 99);
    Progress.SetItemCount(5, 0);
}

/** @brief An eagle without a model, over nothing: it flies on, turns round now and then, and leans into the curve. */
static void TestEagle(void)
{
    static constexpr float kPi = std::numbers::pi_v<float>;
    static constexpr float kFlySpeed = 5.0f;
    static constexpr float kSeconds = 60.0f;
    static constexpr int32_t kFewOf = 100;
    static constexpr int kUp = 1;
    static constexpr int kAhead = 2;

    // One step: as far as asked, there if it is nearer, and round the short way for something behind.
    const tp::K_MATH::CVector North = { 0.0f, 0.0f, 1.0f };
    const tp::K_MATH::CVector Left = { 1.0f, 0.0f, 0.0f };
    const tp::K_MATH::CVector Step = CRunner::StepDirection(North, Left, kPi / 6.0f);
    CHECK(std::fabs(Step.m_X - 0.5f) < 1.0e-5f && std::fabs(Step.m_Y) < 1.0e-5f && Step.m_Z > 0.86f);
    CHECK(CRunner::StepDirection(North, Left, kPi).m_X == 1.0f);
    const tp::K_MATH::CVector Behind = tp::K_MATH::GetDirection({ -0.1f, 0.0f, -1.0f });
    CHECK(CRunner::StepDirection(North, Behind, 0.1f).m_X < -0.09f);
    const tp::K_MATH::CVector Rising = CRunner::StepDirection(North, tp::K_MATH::GetDirection({ 0.0f, 1.0f, 1.0f }), 0.1f);
    CHECK(std::fabs(Rising.m_Y - std::sin(0.1f)) < 1.0e-5f && Rising.m_X == 0.0f);

    ActorMan& Actors = ActorMan::GetInstance();

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        auto& Eagle = static_cast<CActorEagle&>(*Actors.Create(ActorMan::ClassNumber::Eagle, {}));
        Eagle.SetPosition({ 0.0f, 50.0f, 0.0f });
        Eagle.GetRunner().SetSpeeds(FindActorKind("eagle010")->m_Speeds);
        Eagle.Begin();

        float Path = 0.0f;
        float MostLean = 0.0f;
        int32_t OtherSide = 0;

        const auto FrameCount = static_cast<int32_t>(kSeconds * FrameRate);

        for (int32_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            const tp::K_MATH::CVector Before = Eagle.GetPosition();
            const tp::K_MATH::CVector AheadBefore = Eagle.GetMatrix().GetColumn(kAhead);
            const float LeansLeft = tp::K_MATH::DotProduct(Eagle.GetModelPlace().GetColumn(kUp), Eagle.GetMatrix().GetColumn(0));
            Eagle.Execute(1.0f / FrameRate);
            Eagle.UpdateModel(1.0f / FrameRate);
            Eagle.ApplyWay();
            Path += tp::K_MATH::GetLength(Eagle.GetPosition() - Before);

            // How far it leans says how fast it turns in the next frame, and to the same side; but when a curve ends, the way straight on is
            // that of a frame ago, in retail too, and it turns back by that much.
            const float TurnsLeft = AheadBefore.m_Z * Eagle.GetMatrix().GetColumn(kAhead).m_X -
                                    AheadBefore.m_X * Eagle.GetMatrix().GetColumn(kAhead).m_Z;
            OtherSide += TurnsLeft * LeansLeft < -1.0e-6f ? 1 : 0;
            MostLean = std::max(MostLean, std::fabs(LeansLeft));
        }

        CHECK(std::fabs(Eagle.GetPosition().m_Y - 50.0f) < 0.01f);
        CHECK(Path > kFlySpeed * kSeconds * 0.95f && Path < kFlySpeed * kSeconds * 1.01f);
        CHECK(MostLean > 0.05f && MostLean < std::sin(kPi / 6.0f) + 0.01f);
        CHECK(OtherSide * kFewOf < FrameCount);
        Actors.DeleteAll();
    }
}

int main(void)
{
    TestValues();
    TestCalls();
    TestGaps();
    TestCompiled();
    TestAreas();
    TestGroups();
    TestCallbacks();
    TestPhase();
    TestActionTargets();
    TestTalk();
    TestLeading();
    TestLives();
    TestGroupCallbacks();
    TestItemCountCallbacks();
    TestKillCallbacks();
    TestPlayerCallbacks();
    TestThings();
    TestActorRanges();
    TestDestinations();
    TestFlagRows();
    TestLeadingActors();
    TestAnimalPrograms();
    TestAnimalStates();
    TestAnimalWays();
    TestDrops();
    TestEagle();
    TestSceneNames();
    TestProgress();
    TestFade();
    TestCameraCommands();
    TestLeaving();

    printf(s_Failures == 0 ? "all script checks passed\n" : "%d script checks failed\n", s_Failures);

    return s_Failures;
}
