/**
 * @brief Checks of libtp that need no game files. Ours. A failed check prints its line; the exit code is the number of failures.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_estimateDStreamSize
#include <zstd.h>

#include "game/InputManager.h"
#include "game/TitleMenu.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/Text.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/gx/TexHead.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"
#include "libtp/xon/Bxon.h"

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

static void TestHash(void)
{
    // The published FNV-1 test vectors, then a name whose hash docs/formats/pack_bxon.md gives.
    CHECK(tp::fnd::HashText("") == 0x811C9DC5);
    CHECK(tp::fnd::HashText("a") == 0x050C5D7E);
    CHECK(tp::fnd::HashText("foobar") == 0x31F0B262);
    CHECK(tp::fnd::HashText("material/master/master_rs_mlayer0") == 0x7CA4F6EB);
}

static void TestRelPtr(void)
{
    struct Sample
    {
        tp::fnd::RelPtr<char> m_Forward;
        char m_Between[4];
        tp::fnd::RelPtr<char> m_Backward;
        tp::fnd::RelPtr<char> m_Null;
    };

    static const int32_t Image[] = { 4, 0x00636261, -4, 0 };
    const Sample& View = *reinterpret_cast<const Sample*>(Image);

    CHECK(strcmp(View.m_Forward.Get(), "abc") == 0);
    CHECK(View.m_Backward.Get() == View.m_Forward.Get());
    CHECK(View.m_Null.Get() == nullptr);
}

static void TestText(void)
{
    tp::fnd::Text<4> Short("abcdef");
    CHECK(strcmp(Short.Get(), "abc") == 0);

    Short.Set(nullptr);
    CHECK(Short.IsEmpty());

    CHECK(Short.Format("%d", 123));
    CHECK(!Short.Format("%d", 1234));
    CHECK(strcmp(Short.Get(), "123") == 0);

    const tp::fnd::TextFormat<256> Path("%s%s", "data/", "info.arc");
    CHECK(strcmp(Path.Get(), "data/info.arc") == 0);
}

struct SamplePayload
{
    static constexpr uint32_t kTypeId = 0x1234;
    uint32_t m_Value;
};

struct OtherPayload
{
    static constexpr uint32_t kTypeId = 0x1235;
};

static void TestBxon(void)
{
    // Header, the type name "abc" at +20, the payload at +24.
    static uint32_t Image[] = { 0x4E4F5842, 3, 0x1234, 8, 8, 0x00636261, 77 };
    const tp::xon::BxonHeader& Header = *reinterpret_cast<const tp::xon::BxonHeader*>(Image);
    const capgras::ByteRange Bytes(Image, sizeof(Image));

    CHECK(tp::xon::IsBxon(Bytes, Image, sizeof(SamplePayload)));
    CHECK(!tp::xon::IsBxon(Bytes, Image, sizeof(SamplePayload) + 1));
    CHECK(strcmp(Header.m_TypeName.Get(), "abc") == 0);
    CHECK(Header.GetPayload<SamplePayload>() != nullptr && Header.GetPayload<SamplePayload>()->m_Value == 77);
    CHECK(Header.GetPayload<OtherPayload>() == nullptr);

    Image[1] = 2;
    CHECK(Header.GetPayload<SamplePayload>() == nullptr);
}

/**
 * @brief Loads a PACK and, if it is taken, follows everything in it. Returns the bytes of its names and data, 0 if it was refused.
 */
static size_t WalkPack(const std::vector<uint8_t>& Image)
{
    tp::res::ResourcePack Pack{ tp::fnd::HashTextPtr("test") };
    std::string Error;

    if (!Pack.Load(Image, Error))
    {
        return 0;
    }

    size_t Sum = 0;

    for (const tp::res::PackHeader::Import& Import : Pack.GetImports())
    {
        Sum += strlen(Import.m_Name.m_Text.Get());
    }

    for (const tp::res::PackHeader::File& File : Pack.GetFiles())
    {
        const tp::xon::BxonHeader* Bxon = tp::res::ResourcePack::GetBxon(File.m_Document.Get(), File.m_DocumentSize);
        Sum += strlen(File.m_Name.m_Text.Get()) + Pack.GetData(File).size() + (Bxon != nullptr ? strlen(Bxon->m_TypeName.Get()) : 0);
    }

    return Sum;
}

static void TestPack(void)
{
    // One import called "abc", one file called "abc" with a BXON and four bytes in the data part.
    static const uint32_t Words[] = {
        0x4B434150, 4,          112, 108, 4,            // PACK: the magic, the version, the sizes
        1,          20,         0,   0,   1,  16,       // +0x14: one import at +0x2C, no assets, one file at +0x38
        0,          28,         0,                      // +0x2C: the import; its name is at +0x4C
        0,          16,         28,  12,  0x80000000,   // +0x38: the file; its name is at +0x4C, its document at +0x50
        0x00636261,                                     // +0x4C: "abc"
        0x4E4F5842, 3,          1,   8,   8,  0x00636261, 77, // +0x50: BXON, the type name "abc", the payload
        0x12345678,                                     // +0x6C: the data part
    };

    std::vector<uint8_t> Image(sizeof(Words));
    memcpy(Image.data(), Words, sizeof(Words));

    CHECK(WalkPack(Image) == 13); // three texts and the data: 3 + 3 + 3 + 4

    // Damage: no single wrong byte and no cut may lead outside the image. A crash is the failure here.
    static constexpr size_t kHeaderPartSize = 108;
    static constexpr uint8_t kDamage[] = { 0x00, 0x7F, 0x80, 0xFF };

    for (size_t Index = 0; Index < Image.size(); ++Index)
    {
        for (const uint8_t Value : kDamage)
        {
            std::vector<uint8_t> Damaged = Image;
            Damaged[Index] = Value;
            WalkPack(Damaged);
        }

        const std::vector<uint8_t> Cut(Image.begin(), Image.begin() + static_cast<ptrdiff_t>(Index));
        CHECK((WalkPack(Cut) != 0) == (Index == kHeaderPartSize));
    }
}

static void TestTexHead(void)
{
    // A 4 x 4 BC7 texture of one mip: 16 bytes of pixels at +0x10 of the data part, the subresource right behind the header.
    static uint32_t Image[] = {
        4, 4, 1, 1, 16, 0x80000010, 0x01011900, 1, 4, // format byte 25, 2D
        0, 0, 16, 0, 16, 0, 4, 4, 1, 1,               // offset, row pitch, slice pitch, 4 x 4 x 1, one row of blocks
    };

    const tp::gx::tpGxTexHead& Texture = *reinterpret_cast<const tp::gx::tpGxTexHead*>(Image);
    const capgras::ByteRange Bytes(Image, sizeof(Image));

    CHECK(Texture.HasData() && Texture.GetDataOffset() == 0x10);
    CHECK(Texture.m_Dimension == tp::gx::TexDimension::Tex2D);
    CHECK(tp::rhi::GetDxgiFormat(Texture.GetFormat()) == DXGI_FORMAT_BC7_UNORM);
    CHECK(tp::rhi::GetDxgiFormat(tp::rhi::Format::Unknown) == DXGI_FORMAT_UNKNOWN);
    CHECK(Texture.IsIntact(Bytes));

    Image[4] = 15; // one byte of pixels too few
    CHECK(!Texture.IsIntact(Bytes));

    Image[6] = 0x0101FF00; // a format byte past the table
    CHECK(Texture.GetFormat() == tp::rhi::Format::Unknown);
}

/**
 * @brief Writes down what the manager calls, and needs two frames to start.
 */
class RecordingTask final : public tp::fwk::GameLoopTask
{
public:
    RecordingTask(char Letter, std::string& Record) : m_Letter(Letter), m_Record(Record) {}

    bool OnInitialize(State) override { return ++m_InitializeCalls == 2; }
    bool OnFinalize(void) override
    {
        m_Record += '-';
        m_Record += m_Letter;

        return true;
    }
    void OnUpdate(const tp::fwk::FrameInfo&) override { m_Record += m_Letter; }

private:
    char m_Letter;
    std::string& m_Record;
    int32_t m_InitializeCalls = 0;
};

static void TestTaskManager(void)
{
    std::string Record;
    RecordingTask Low('l', Record);
    RecordingTask High('h', Record);
    RecordingTask Newer('n', Record);
    RecordingTask Paused('p', Record);
    RecordingTask Scene('s', Record);
    tp::fwk::GameLoopTaskManager Manager;
    const tp::fwk::FrameInfo Frame;

    Manager.Add(Low, 1, true);
    Manager.Add(High, 5, true);
    Manager.Add(Newer, 1, true);
    Manager.Add(Paused, 9, false);
    Manager.Add(Scene, 3, true, tp::fwk::GameLoopTask::Group::Game);

    Manager.SystemUpdate();
    Manager.RunOnUpdate(Frame);
    CHECK(Record.empty()); // nobody has finished starting

    Manager.SystemUpdate();
    Manager.RunOnUpdate(Frame);
    CHECK(Record == "hsnl"); // by priority, the newer of two equal ones first, the paused one not at all

    Record.clear();
    CHECK(Manager.Finalize(1000));
    CHECK(Record == "-s-l-h-n-p"); // the higher group first
}

/** @brief Makes a relative pointer reach Target. */
template <typename T>
static void SetRelPtr(tp::fnd::RelPtr<T>& Pointer, const void* Target)
{
    const int32_t Offset = static_cast<int32_t>(static_cast<const uint8_t*>(Target) - reinterpret_cast<const uint8_t*>(&Pointer));
    memcpy(static_cast<void*>(&Pointer), &Offset, sizeof(Offset));
}

static bool IsNear(float Value, float Expected)
{
    static constexpr float kTolerance = 0.0001f;

    return Value > Expected - kTolerance && Value < Expected + kTolerance;
}

static void TestTandaTracks(void)
{
    using tp::tanda::Interpolation;

    // Held for a second, then a line, then a curve that starts and ends flat, then nothing more.
    struct
    {
        tp::tanda::Table<tp::tanda::ScalarKey> m_Track;
        tp::tanda::ScalarKey m_Keys[4] = {
            { 1.0f, 10.0f, 10.0f, 10.0f, Interpolation::Hold, {} },
            { 2.0f, 20.0f, 20.0f, 20.0f, Interpolation::Linear, {} },
            { 3.0f, 0.0f, 0.0f, 0.0f, Interpolation::Bezier, {} },
            { 4.0f, 8.0f, 8.0f, 8.0f, Interpolation::Hold, {} },
        };
    } Image;

    Image.m_Track.m_Count = 4;
    SetRelPtr(Image.m_Track.m_First, Image.m_Keys);

    CHECK(tp::tanda::Evaluate(Image.m_Track, 0.0f) == 10.0f); // before the first key
    CHECK(tp::tanda::Evaluate(Image.m_Track, 1.9f) == 10.0f);
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 2.25f), 15.0f));
    CHECK(tp::tanda::Evaluate(Image.m_Track, 9.0f) == 8.0f); // after the last

    // Controls on the ends make a straight line, as in retail; others bend it.
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 3.25f), 2.0f));
    Image.m_Keys[2].m_ControlOut = 4.0f;
    CHECK(IsNear(tp::tanda::Evaluate(Image.m_Track, 3.5f), 0.375f * 4.0f + 0.375f * 8.0f + 0.125f * 8.0f));

    Image.m_Track.m_Count = 0;
    CHECK(tp::tanda::Evaluate(Image.m_Track, 1.0f) == 0.0f);
}

/** @brief A composition like the title's: "open" leads to "show", which repeats, and "close" to a marker that does not exist. */
static void TestTandaMarkers(void)
{
    static constexpr char kNames[4][8] = { "open", "show", "close", "gone" };

    struct
    {
        tp::tanda::Composition m_Scene;
        tp::tanda::Marker m_Markers[3];
        char m_Names[4][8];
    } Image = {};

    memcpy(Image.m_Names, kNames, sizeof(kNames));

    static constexpr float kTimes[] = { 0.0f, 2.0f, 2.5f };
    static constexpr size_t kFollowers[] = { 1, 1, 3 };

    for (size_t Index = 0; Index < std::size(kTimes); ++Index)
    {
        tp::tanda::Marker& Moment = Image.m_Markers[Index];
        Moment.m_Name.m_Hash = tp::fnd::HashText(kNames[Index]);
        Moment.m_NextName.m_Hash = tp::fnd::HashText(kNames[kFollowers[Index]]);
        Moment.m_Time = kTimes[Index];
        SetRelPtr(Moment.m_Name.m_Text, Image.m_Names[Index]);
        SetRelPtr(Moment.m_NextName.m_Text, Image.m_Names[kFollowers[Index]]);
    }

    Image.m_Scene.m_End = 3.0f;
    Image.m_Scene.m_Markers.m_Count = static_cast<uint32_t>(std::size(kTimes));
    SetRelPtr(Image.m_Scene.m_Markers.m_First, Image.m_Markers);

    const tp::tanda::ResTanda Document;
    const tp::res::ResourcePack Pack(tp::fnd::HashTextPtr("test"));
    tp::tanda::CompositionNode Node(nullptr, nullptr, Image.m_Scene, Document, Pack);

    Node.Update(3.5f); // no marker: from the end back to the start
    CHECK(Node.GetTime() == 0.0f && !Node.IsAtMarker("open"));

    CHECK(Node.PlayMarker("open") && !Node.PlayMarker("nothing"));
    Node.Update(1.0f);
    CHECK(Node.PlayMarker("open") && Node.GetTime() == 1.0f); // asked for again, it goes on
    CHECK(Node.PlayMarker("open", true) && Node.GetTime() == 0.0f);

    Node.Update(2.25f);
    CHECK(Node.IsAtMarker("show") && Node.GetTime() == 2.0f);
    Node.Update(0.25f);
    CHECK(Node.GetTime() == 2.25f);
    Node.Update(0.25f);
    CHECK(Node.IsAtMarker("show") && Node.GetTime() == 2.0f); // it repeats

    CHECK(Node.PlayMarker("close"));
    Node.Update(1.0f);
    CHECK(Node.IsAtMarker("close") && Node.GetTime() == 3.0f); // nothing follows: it stays at the end
}

static void TestZstdVersion(void)
{
    // Retail's copy of zstd has this size built in: 2 * 80132 bytes for a window of 0 (read at 0x14090AB60).
    CHECK(ZSTD_versionNumber() == 10308);
    CHECK(ZSTD_estimateDStreamSize(0) == 160264);
}

/**
 * @brief Plays the title's markers without pictures. The seconds are those of the game's .tanda files, a marker's time to the next one.
 */
class FakeTitleView final : public TitleMenuView
{
public:
    void PlayMarker(TitleNode Node, TitleMarker Marker, bool IsForced) override
    {
        const auto Found = m_Markers.find(Node);

        if (IsForced || Found == m_Markers.end() || Found->second.m_Marker != Marker)
        {
            m_Markers[Node] = { Marker, 0.0f, true };
        }

        if (Marker == TitleMarker::In)
        {
            m_Order += Node == TitleNode::Warning2 ? 'w' : Node == TitleNode::SquareEnix ? 's' : Node == TitleNode::Toylogic ? 't' : 'b';
        }
    }

    bool IsAtMarker(TitleNode Node, TitleMarker Marker) const override
    {
        const auto Found = m_Markers.find(Node);

        return Found != m_Markers.end() && Found->second.m_bIsAtMarker && Found->second.m_Marker == Marker;
    }

    void SetLayerVisible(TitleNode Node, const char* Layer, bool IsVisible) override
    {
        const std::string Name = std::to_string(static_cast<uint32_t>(Node)) + ":" + Layer;

        if (IsVisible)
        {
            m_Visible.insert(Name);
        }
        else
        {
            m_Visible.erase(Name);
        }
    }

    int32_t FindButtonAt(float, float Y) const override { return static_cast<int32_t>(Y); }
    void PlaySe(TitleSound Sound) override { m_Sounds.push_back(Sound); }
    void OpenDialog(TitleDialog Dialog) override { m_Dialogs.push_back(Dialog); }
    DialogAnswer GetDialogAnswer(TitleDialog) override { return m_Answer; }
    void StartMovie(const char* Name) override { m_Movies.push_back(Name); }

    void Advance(float DeltaSeconds)
    {
        for (auto& [Node, State] : m_Markers)
        {
            State.m_Seconds += DeltaSeconds;
            const bool IsList = Node == TitleNode::MenuList;

            switch (State.m_Marker)
            {
            case TitleMarker::Open:
                GoOn(State, IsList ? 0.833f : 2.0f, TitleMarker::Show);
                break;
            case TitleMarker::Close:
                GoOn(State, IsList ? 0.833f : 0.984f, TitleMarker::Hide);
                break;
            case TitleMarker::In:
                GoOn(State, 0.634f, TitleMarker::Show);
                break;
            case TitleMarker::Out:
                GoOn(State, 0.367f, TitleMarker::Hide);
                break;
            case TitleMarker::Enter:
                State.m_bIsAtMarker = State.m_Seconds < 0.667f; // goes on to one the title does not know
                break;
            default:
                break;
            }
        }
    }

    std::string m_Order;
    std::set<std::string> m_Visible;
    std::vector<TitleSound> m_Sounds;
    std::vector<TitleDialog> m_Dialogs;
    std::vector<std::string> m_Movies;
    DialogAnswer m_Answer = DialogAnswer::Pending;

private:
    struct NodeState
    {
        TitleMarker m_Marker = TitleMarker::Hide;
        float m_Seconds = 0.0f;
        bool m_bIsAtMarker = false;
    };

    static void GoOn(NodeState& State, float Seconds, TitleMarker Next)
    {
        if (State.m_Seconds >= Seconds)
        {
            State.m_Marker = Next;
            State.m_Seconds = 0.0f;
        }
    }

    std::map<TitleNode, NodeState> m_Markers;
};

/** @brief A title and its view, stepped together. The frame time is chosen so that no wait ends exactly on a frame. */
struct TitleBench
{
    using Title = TitleMenuRootSequence;

    static constexpr float kFrame = 0.016f;

    explicit TitleBench(TextLanguage Language, const TitleSaveInfo& Saves = {}) : m_Title(m_View, Language, Saves) {}

    void Step(const MenuInput& Input = {})
    {
        m_Title.Update(Input, kFrame);
        m_View.Advance(kFrame);
    }

    /** @return the seconds it took. */
    float RunUntil(Title::State State, float MostSeconds = 60.0f)
    {
        float Seconds = 0.0f;

        while ((m_Title.GetState() != State || m_Title.IsInTransition()) && Seconds < MostSeconds)
        {
            Step();
            Seconds += kFrame;
        }

        return Seconds;
    }

    /** @brief Lets every transition end, and those that begin when it has ended. */
    void Settle(void)
    {
        static constexpr int32_t kQuietFrames = 3;

        for (int32_t Quiet = 0; Quiet < kQuietFrames; ++Quiet)
        {
            Step();

            if (m_Title.IsInTransition())
            {
                Quiet = -1;
            }
        }
    }

    void Press(uint8_t MenuInput::*Button)
    {
        MenuInput Input;
        Input.m_bIsActive = true;
        Input.*Button = BUTTON_PRESSED | BUTTON_HELD;
        Step(Input);
        Settle();
    }

    void PressAny(void)
    {
        MenuInput Input;
        Input.m_bHasAnyButton = true;
        Step(Input);
    }

    void GoToMainMenu(void)
    {
        m_Title.Start(Title::StartMode::PressAnyButton);
        Settle();
        PressAny();
        RunUntil(Title::State::MainMenu);
        Settle();
        m_View.m_Sounds.clear();
    }

    FakeTitleView m_View;
    Title m_Title;
};

static void TestTitleLogos(void)
{
    using Title = TitleMenuRootSequence;

    TitleBench English(TextLanguage::English);
    English.m_Title.Start(Title::StartMode::Logos);
    const float Seconds = English.RunUntil(Title::State::PressAnyButton);

    // Two logos of 0.634 + 5 + 0.367 seconds, 1 second, and the title's 2 seconds of opening.
    CHECK(English.m_View.m_Order == "sbt");
    CHECK(Seconds > 15.0f && Seconds < 15.3f);

    TitleBench Japanese(TextLanguage::Japanese);
    Japanese.m_Title.Start(Title::StartMode::Logos);
    Japanese.RunUntil(Title::State::PressAnyButton);
    CHECK(Japanese.m_View.m_Order == "wbst");
    CHECK(Japanese.m_View.m_Visible.count("0:rubi_01jp") == 1 && Japanese.m_View.m_Visible.count("0:mark_r") == 1);
    CHECK(Japanese.m_View.m_Visible.count("0:mark_tm") == 0);

    // A button during each logo leaves only the transitions and the last second.
    TitleBench Skipped(TextLanguage::English);
    Skipped.m_Title.Start(Title::StartMode::Logos);
    float SkippedSeconds = 0.0f;

    while (Skipped.m_Title.GetState() == Title::State::Logos && SkippedSeconds < 60.0f)
    {
        Skipped.PressAny();
        Skipped.Step();
        SkippedSeconds += 2 * TitleBench::kFrame;
    }

    CHECK(SkippedSeconds > 3.0f && SkippedSeconds < 3.3f);
}

static void TestTitleFlow(void)
{
    using Title = TitleMenuRootSequence;

    TitleBench Bench(TextLanguage::English);
    const Title& Menu = Bench.m_Title;
    Bench.GoToMainMenu();
    CHECK(Menu.GetState() == Title::State::MainMenu && Menu.GetSelection() == 0);
    CHECK(Menu.GetButtonText(0) == TitleText::NewGame && Menu.GetButtonText(3) == TitleText::Quit);
    CHECK(Menu.IsButtonEnabled(1)); // Load Game without a save

    // One picture in each of the three layers of each button, and nothing for the other texts and languages.
    CHECK(Bench.m_View.m_Visible.count("2:off_txtimg/off_newgame_02en") == 1);
    CHECK(Bench.m_View.m_Visible.count("5:enter_txtimg/on_quit_02en") == 1);
    CHECK(Bench.m_View.m_Visible.size() == 3 * 4 + 1); // and mark_tm

    Bench.Press(&MenuInput::m_PadUp);
    CHECK(Menu.GetSelection() == 3 && Bench.m_View.IsAtMarker(TitleNode::Button4, TitleMarker::Select));
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Button1, TitleMarker::Normal));
    Bench.Press(&MenuInput::m_KeyDown);
    CHECK(Menu.GetSelection() == 0);
    CHECK((Bench.m_View.m_Sounds == std::vector<TitleSound>{ TitleSound::Cursor, TitleSound::Cursor }));

    Bench.Press(&MenuInput::m_KeyDecide);
    CHECK(Menu.GetState() == Title::State::Difficulty && Menu.GetSelection() == 1);
    CHECK(Menu.GetButtonText(1) == TitleText::Normal && !Menu.IsButtonEnabled(3));

    Bench.Press(&MenuInput::m_PadUp);
    Bench.Press(&MenuInput::m_PadUp);
    CHECK(Menu.GetSelection() == 2); // over the empty button

    Bench.Press(&MenuInput::m_PadCancel);
    CHECK(Menu.GetState() == Title::State::MainMenu && Menu.GetSelection() == 0);
    Bench.Press(&MenuInput::m_KeyDecide);
    Bench.Press(&MenuInput::m_StickDown);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Menu.IsDone() && Menu.GetResult() == Title::Result::NewGame && Menu.GetDifficulty() == Title::Difficulty::Hard);
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Title, TitleMarker::Hide));
}

static void TestTitleWindows(void)
{
    using Title = TitleMenuRootSequence;

    TitleSaveInfo Saves;
    Saves.m_bHasSave = true;
    TitleBench Bench(TextLanguage::French, Saves);
    Bench.GoToMainMenu();
    CHECK(Bench.m_Title.GetSelection() == 1); // Load Game

    // The window of "quit": nothing else counts while it is open.
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDown);
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK((Bench.m_View.m_Dialogs == std::vector<TitleDialog>{ TitleDialog::Quit }));
    Bench.Press(&MenuInput::m_PadDown);
    CHECK(Bench.m_Title.GetSelection() == 3);

    Bench.m_View.m_Answer = DialogAnswer::No;
    Bench.Settle();
    CHECK(!Bench.m_Title.IsQuitRequested() && Bench.m_Title.GetState() == Title::State::MainMenu);
    Bench.m_View.m_Answer = DialogAnswer::Yes;
    Bench.Press(&MenuInput::m_PadDecide);
    CHECK(Bench.m_Title.IsQuitRequested());

    // Cancel, then nothing for 30 seconds: a movie, and the title comes back.
    Bench.Press(&MenuInput::m_KeyCancel);
    CHECK(Bench.m_Title.GetState() == Title::State::PressAnyButton && !Bench.m_Title.IsButtonEnabled(0));
    const float Seconds = Bench.RunUntil(Title::State::Movie);
    CHECK(Seconds > 29.0f && Seconds < 31.1f);
    Bench.RunUntil(Title::State::PressAnyButton);
    CHECK((Bench.m_View.m_Movies == std::vector<std::string>{ "MOVIE_ATRACT_REPLICANT" }));
    CHECK(Bench.m_View.IsAtMarker(TitleNode::Title, TitleMarker::Show));
}

static void TestTitleRepeat(void)
{
    TitleBench Bench(TextLanguage::English);
    Bench.GoToMainMenu();

    MenuInput Input;
    Input.m_bIsActive = true;
    Input.m_PadDown = BUTTON_PRESSED | BUTTON_HELD;
    Bench.Step(Input);
    Input.m_PadDown = BUTTON_HELD;

    // 13 frames of 16 ms pass 0.2 seconds, then 6 frames pass 0.09.
    static constexpr int32_t kFirstFrames = 13;
    static constexpr int32_t kNextFrames = 6;

    for (int32_t Frame = 0; Frame < kFirstFrames - 1; ++Frame)
    {
        Bench.Step(Input);
    }

    CHECK(Bench.m_View.m_Sounds.size() == 1);

    for (int32_t Frame = 0; Frame < 1 + 3 * kNextFrames; ++Frame)
    {
        Bench.Step(Input);
    }

    CHECK(Bench.m_View.m_Sounds.size() == 5);

    // The mouse only counts when it moves, and nothing counts in a window that is not active.
    MenuInput Mouse;
    Mouse.m_bIsActive = true;
    Mouse.m_MouseY = 2.0f;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 1);
    Mouse.m_bHasMouseMoved = true;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 2);
    Mouse.m_bIsActive = false;
    Mouse.m_MouseY = 0.0f;
    Bench.Step(Mouse);
    CHECK(Bench.m_Title.GetSelection() == 2);
}

static void TestInput(void)
{
    using tp::hid::KeyCode;

    // Every number is given once, but for the many virtual keys the engine does not know.
    std::set<KeyCode> Codes;
    int32_t Known = 0;

    for (uint32_t VirtualKey = 0; VirtualKey < tp::hid::kKeyCount; ++VirtualKey)
    {
        const KeyCode Code = tp::hid::GetKeyCode(VirtualKey);
        Known += Code != KeyCode::None ? 1 : 0;
        Codes.insert(Code);
    }

    CHECK(Known == static_cast<int32_t>(tp::hid::kLastKeyCode));
    CHECK(Codes.size() == tp::hid::kLastKeyCode + 1);
    CHECK(tp::hid::GetKeyCode('W') == KeyCode::W && tp::hid::GetKeyCode(VK_RETURN) == KeyCode::Enter);

    InputManager Manager;
    tp::hid::Keyboard::KeySet Keys;
    tp::hid::MouseRawState Mouse;
    std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
    const MenuInput& Input = Manager.GetMenuInput();

    // A key held while the window becomes active is not pressed.
    Keys.set(static_cast<size_t>(KeyCode::Enter));
    Manager.Update(Keys, Mouse, Pads, false);
    Manager.Update(Keys, Mouse, Pads, true);
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_bIsActive && Input.m_KeyDecide == BUTTON_HELD && !Input.IsDecidePressed() && !Input.m_bHasAnyButton);

    Keys.reset();
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_KeyDecide == BUTTON_RELEASED);
    Keys.set(static_cast<size_t>(KeyCode::Escape));
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.IsCancelPressed() && Input.m_bHasAnyButton && !Input.m_bHasAnyPadButton);

    // The second pad takes over with its first button. Its stick points up more than right.
    static constexpr int32_t kFarOut = 30000;
    static constexpr int32_t kInDeadZone = 7000;
    Pads[1].m_bIsConnected = true;
    Pads[1].m_Buttons = tp::hid::PAD_A;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.IsDecidePressed() && Input.m_bHasAnyPadButton);

    Pads[1].m_Buttons = 0;
    Pads[1].m_LeftStickY = kInDeadZone;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_StickUp == 0);
    Pads[1].m_LeftStickX = kFarOut - 1;
    Pads[1].m_LeftStickY = kFarOut;
    Manager.Update(Keys, Mouse, Pads, true);
    CHECK(Input.m_StickUp == (BUTTON_PRESSED | BUTTON_HELD) && Input.m_StickDown == 0 && !Input.m_bHasAnyButton);

    // Nothing counts without the window.
    Pads[1].m_Buttons = tp::hid::PAD_B;
    Manager.Update(Keys, Mouse, Pads, false);
    CHECK(!Input.m_bIsActive && !Input.IsCancelPressed() && !Input.m_bHasAnyButton);
}

/** @brief A font document with a wide, a narrow and an empty glyph, for a size of 10, as a PACK would hold it. */
static std::vector<uint8_t> MakeFontDocument(void)
{
    using namespace tp::tanda;

    struct Document
    {
        int32_t m_Header[5];
        int32_t m_Param[11];
        FontGlyph m_Glyphs[3];
        int32_t m_Texture[3];
        char m_Name[4];
    };

    static constexpr FontGlyph kGlyphs[] = {
        { ' ', 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 0, 0, 0, 0, 0, 0 },
        { 'A', 0.0f, 0.0f, 0.5f, 0.5f, 1.0f, -8.0f, 10.0f, 8, 8, 0, 2, 0, 0 },
        { 0xA9, 0.5f, 0.0f, 1.0f, 0.5f, -1.0f, -8.0f, 20.0f, 18, 8, 0, 3, 1, 0 },
    };

    // The pointers count from where they are themselves.
    const auto Distance = [](size_t From, size_t To) { return static_cast<int32_t>(To) - static_cast<int32_t>(From); };
    const float Metrics[] = { 8.0f, -2.0f, 20.0f, 6.0f, 4.0f };

    Document Font = {};
    memcpy(&Font.m_Header[0], tp::xon::kBxonMagic, sizeof(tp::xon::kBxonMagic));
    Font.m_Header[1] = static_cast<int32_t>(tp::xon::kBxonVersion);
    Font.m_Header[2] = static_cast<int32_t>(tpTandaFontSdfParam::kTypeId);
    Font.m_Header[3] = Distance(12, offsetof(Document, m_Name));
    Font.m_Header[4] = Distance(16, offsetof(Document, m_Param));

    const size_t Param = offsetof(Document, m_Param);
    memcpy(&Font.m_Param[1], Metrics, sizeof(Metrics));
    Font.m_Param[6] = 10;
    Font.m_Param[7] = static_cast<int32_t>(std::size(kGlyphs));
    Font.m_Param[8] = Distance(Param + 32, offsetof(Document, m_Glyphs));
    Font.m_Param[9] = 1;
    Font.m_Param[10] = Distance(Param + 40, offsetof(Document, m_Texture));
    memcpy(Font.m_Glyphs, kGlyphs, sizeof(kGlyphs));
    Font.m_Texture[1] = Distance(offsetof(Document, m_Texture) + 4, offsetof(Document, m_Name));
    memcpy(Font.m_Name, "tex", sizeof(Font.m_Name));

    const uint8_t* Bytes = reinterpret_cast<const uint8_t*>(&Font);

    return std::vector<uint8_t>(Bytes, Bytes + sizeof(Font));
}

static void TestFont(void)
{
    using namespace tp::tanda;

    std::string_view Text = "A\xC2\xA9\xE3\x81\x82\xF0\x9F\x8E\xAE\xC2";
    CHECK(TakeCharacter(Text) == 'A');
    CHECK(TakeCharacter(Text) == 0xA9);
    CHECK(TakeCharacter(Text) == 0x3042);
    CHECK(TakeCharacter(Text) == 0x1F3AE);
    CHECK(TakeCharacter(Text) == 0xFFFD && Text.empty()); // cut off in the middle

    const std::vector<uint8_t> Document = MakeFontDocument();
    ResFontSdf Font;
    Font.SetHeader(tp::fnd::HashTextPtr("font.bfnt"), Document);
    Font.Init();
    CHECK(Font.FindGlyph('A') != nullptr && Font.FindGlyph('B') == nullptr && Font.FindGlyph(0xFFFFFFFF) == nullptr);

    // Twice the font's size: "A (c)" is 2 * (10 + 5 + 20) wide, less what the first letter would be away from the edge.
    TextSource Style = {};
    Style.m_Size = 20;
    Style.m_ScaleX = 1.0f;
    Style.m_ScaleY = 1.0f;
    Style.m_BoxX = -100.0f;
    Style.m_BoxY = 7.0f;
    Style.m_BoxWidth = 200.0f;
    Style.m_BoxHeight = 50.0f;
    Style.m_bHasBox = true;

    std::vector<Letter> Letters = LayOutText("A B\xC2\xA9", Style, Font);
    CHECK(Letters.size() == 2); // the space has no picture, the font no B
    CHECK(Letters[0].m_Left == -100.0f && Letters[0].m_Right == -84.0f);
    CHECK(Letters[0].m_Top == 7.0f + 2 * (6.0f - 8.0f) && Letters[0].m_Bottom == Letters[0].m_Top + 16.0f);
    CHECK(Letters[1].m_Left == -100.0f + 2 * (-1.0f + 15.0f - 1.0f));

    Style.m_AlignX = TextAlignX::Center;
    Letters = LayOutText("A \xC2\xA9", Style, Font);
    CHECK(Letters[0].m_Left == -34.0f);

    Style.m_AlignX = TextAlignX::Right;
    Style.m_AlignY = TextAlignY::Bottom;
    Style.m_LineHeight = 25;
    Letters = LayOutText("A\r\nA", Style, Font);
    CHECK(Letters.size() == 2 && Letters[0].m_Left == 82.0f && Letters[1].m_Left == 82.0f);
    CHECK(Letters[0].m_Top == 7.0f && Letters[1].m_Top == 32.0f);
}

int main(void)
{
    TestHash();
    TestRelPtr();
    TestText();
    TestBxon();
    TestPack();
    TestTexHead();
    TestTaskManager();
    TestTandaTracks();
    TestTandaMarkers();
    TestTitleLogos();
    TestTitleFlow();
    TestTitleWindows();
    TestTitleRepeat();
    TestInput();
    TestFont();
    TestZstdVersion();

    printf("libtp_tests: %d failures\n", s_Failures);

    return s_Failures;
}
