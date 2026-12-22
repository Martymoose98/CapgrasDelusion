/**
 * @brief Checks of libtp and the game's classes that need no game files. Ours. A failed check prints its line; the exit code is the
 * number of failures.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_estimateDStreamSize
#include <zstd.h>

#include "game/BgManager.h"
#include "game/CHandleMan.h"
#include "game/CTask.h"
#include "game/CTitleTask.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SafeHandle.h"
#include "libtp/fnd/Text.h"
#include "libtp/fwk/ActorManager.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/gx/TexHead.h"
#include "libtp/res/ResourcePack.h"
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

struct HandledObject
{
    static constexpr uint32_t kCapacity = 3;
    using Handle = tp::fnd::SafeHandle<HandledObject, kCapacity>;

    Handle::Node m_Node{ *this };
};

static void TestSafeHandle(void)
{
    static_assert(tp::fwk::Actor::Handle::kIndexBits == 13 && tp::fwk::Actor::Handle::kNoSerial == 0x7FFFF); // read in 0x14003F1E0

    CHECK(HandledObject::Handle().Get() == nullptr);

    auto First = std::make_unique<HandledObject>();
    auto Second = std::make_unique<HandledObject>();
    const HandledObject::Handle Stale = First->m_Node.GetHandle();
    CHECK(Stale.Get() == First.get());

    First.reset();
    CHECK(Stale.Get() == nullptr);

    // Two more fill the table, the second of them in the place of the first object. The old handle does not find it.
    HandledObject Third;
    auto Fourth = std::make_unique<HandledObject>();
    CHECK(Stale.Get() == nullptr);
    CHECK(Fourth->m_Node.GetHandle().Get() == Fourth.get() && Third.m_Node.GetHandle().Get() == &Third);

    {
        const HandledObject TooMany;
        CHECK(TooMany.m_Node.GetHandle().Get() == nullptr);
    }

    // The one without a place took nobody else's with it.
    CHECK(Second->m_Node.GetHandle().Get() == Second.get());
    CHECK(Fourth->m_Node.GetHandle().Get() == Fourth.get());
}

static void TestCHandleMan(void)
{
    CHandleMan<int, 3> Handles;
    int Objects[4] = {};

    CHandle<int> First = Handles.Allocate(Objects[0]);
    const CHandle<int> Copy = First;
    CHECK(First.m_Index == 2 && First.m_Serial == 2); // the last place and the first number, as 0x1400B1550 leaves them
    CHECK(Handles.Find(First) == &Objects[0]);
    CHECK(Handles.Find({}) == nullptr);

    Handles.Release(First);
    CHECK(Handles.Find(First) == nullptr && Handles.Find(Copy) == nullptr);

    const CHandle<int> Second = Handles.Allocate(Objects[1]);
    CHECK(Second.m_Index == Copy.m_Index && Second.m_Serial != Copy.m_Serial); // the place that was freed last
    CHECK(Handles.Find(Copy) == nullptr && Handles.Find(Second) == &Objects[1]);

    CHandle<int> Stale = Copy;
    Handles.Release(Stale); // takes nothing from the new owner
    CHECK(Handles.Find(Second) == &Objects[1]);

    Handles.Allocate(Objects[2]);
    Handles.Allocate(Objects[3]);
    CHECK(Handles.Allocate(Objects[0]) == CHandle<int>()); // full
}

/** @brief Writes its letter and one for each call into a record. */
class RecordingComponent final : public tp::fwk::ActorComponent
{
public:
    RecordingComponent(char Letter, std::string& Record, int32_t FramesToCreate = 0)
        : m_Letter(Letter), m_Record(Record), m_FramesToCreate(FramesToCreate)
    {
    }

    bool IsCreated(void) override { return m_FramesToCreate == 0; }
    void Create(void) override { --m_FramesToCreate; }
    void OnActiveChanged(bool IsActive) override { Write(IsActive ? '+' : '-'); }
    void OnPreUpdate(const tp::fwk::ActorFrame&) override { Write('1'); }
    void OnUpdate(const tp::fwk::ActorFrame& Frame) override
    {
        Write('2');
        m_LastDelta = Frame.m_ActorDeltaSeconds;
    }
    void OnPreUpdatePosition(const tp::fwk::ActorFrame&) override { Write('3'); }
    void OnUpdatePosition(const tp::fwk::ActorFrame&) override { Write('4'); }
    void OnPostUpdatePosition(const tp::fwk::ActorFrame&) override { Write('5'); }

    float m_LastDelta = 0.0f;

private:
    void Write(char What)
    {
        m_Record += m_Letter;
        m_Record += What;
    }

    char m_Letter;
    std::string& m_Record;
    int32_t m_FramesToCreate;
};

static void TestActorManager(void)
{
    static constexpr const char* kGroups[] = { "first", "second" };
    std::string Record;
    tp::fwk::ActorManager Manager;
    Manager.Initialize(kGroups);

    const auto Add = [&Manager, &Record](char Letter, uint8_t Group, int32_t FramesToCreate, tp::fwk::Actor* Parent)
    {
        tp::fwk::ActorSeed Seed;
        Seed.m_Group = Group;

        auto Made = std::make_unique<tp::fwk::Actor>(Seed);
        Made->AddComponent(std::make_unique<RecordingComponent>(Letter, Record, FramesToCreate));
        Made->SetParent(Parent);

        return Manager.Add(std::move(Made));
    };

    // The later group first, to see that the order is the groups' and not the actors'.
    const tp::fwk::Actor::Handle Late = Add('b', 1, 0, nullptr);
    const tp::fwk::Actor::Handle Slow = Add('a', 0, 1, nullptr);
    const tp::fwk::Actor::Handle Child = Add('c', 0, 0, Slow.Get());

    Manager.CreateUpdate();
    CHECK(Record == "b+"); // a needs a frame more, and c waits for a

    Record.clear();
    Manager.CreateUpdate();
    CHECK(Record == "a+c+");

    tp::fwk::FrameInfo Frame;
    Frame.m_DeltaSeconds = 0.5f;
    Late.Get()->SetTimeScale(0.5f);
    auto Watched = std::make_unique<RecordingComponent>('w', Record);
    const RecordingComponent& Watch = *Watched;
    Late.Get()->AddComponent(std::move(Watched));

    Record.clear();
    Manager.PreUpdate(Frame);
    Manager.Update(Frame);
    Manager.PreUpdatePosition(Frame);
    CHECK(Record == "a1c1b1w1a2c2b2w2a3c3b3w3"); // one phase over everybody, then the next
    CHECK(Watch.m_LastDelta == 0.25f);

    Record.clear();
    Manager.RequestActive(*Child.Get(), false);
    Manager.Update(Frame);
    CHECK(Record == "a2c2b2w2"); // asked, but not changed before the next CreateUpdate
    Record.clear();
    Manager.CreateUpdate();
    Manager.Update(Frame);
    CHECK(Record == "c-a2b2w2");

    Manager.RequestDestroy(*Slow.Get());
    Manager.CreateUpdate();
    CHECK(Slow.Get() != nullptr && Slow.Get()->GetState() == tp::fwk::Actor::State::Destroyed); // there until the frame ends
    Manager.DestroyUpdate();
    CHECK(Slow.Get() == nullptr && Manager.GetActorCount() == 2);

    CHECK(Manager.Create("AreaActor", {}).Get() == nullptr); // a class nobody registered
    Manager.Finalize();
    CHECK(Late.Get() == nullptr && Manager.GetActorCount() == 0);
}

/** @brief Writes down what the task list calls: u update, l late update, d draw, + start, - end. */
class RecordingCTask final : public CTask
{
public:
    RecordingCTask(char Letter, std::string& Record) : m_Letter(Letter), m_Record(Record) {}

    void OnStart(int32_t Argument) override { Write('+', Argument); }
    void OnEnd(int32_t Argument) override { Write('-', Argument); }
    void Update(float) override { Write('u', 0); }
    void LateUpdate(float) override { Write('l', 0); }
    void Draw(void) override { Write('d', 0); }

private:
    void Write(char What, int32_t Argument)
    {
        m_Record += What;
        m_Record += m_Letter;

        if (Argument != 0)
        {
            m_Record += std::to_string(Argument);
        }
    }

    char m_Letter;
    std::string& m_Record;
};

static void TestCTaskManager(void)
{
    std::string Record;
    RecordingCTask Late('z', Record);
    RecordingCTask First('a', Record);
    RecordingCTask Second('b', Record);
    CTaskManager Manager;

    CHECK(Manager.Register(Late, 1, true, 5, 0)); // updated last, drawn first
    CHECK(Manager.Register(First, 2, true, 3));
    CHECK(Manager.Register(Second, 3, false, 3));
    CHECK(!Manager.Register(Second, 3, false, 3));
    CHECK(Record == "+z+a");

    Record.clear();
    Manager.RequestChange(Second, true, 7, false);
    CHECK(Record.empty() && !Second.IsActive()); // not before the next frame
    Manager.ApplyRequests();
    Manager.Update(0.0f);
    Manager.LateUpdate(0.0f);
    Manager.Draw();
    CHECK(Record == "+b7uaubuzlalblzdzdadb"); // the lower priority first, the older of two equal ones first

    Record.clear();
    Manager.RequestChange(First, false, 4, false);
    Manager.Update(0.0f);
    CHECK(Record == "ubuz"); // whoever was asked to end is not updated any more

    Record.clear();
    Manager.RequestChange(First, true, 5, false); // does the waiting end first
    CHECK(Record == "-a4");
    Manager.ApplyRequests();
    CHECK(Record == "-a4+a5");

    Record.clear();
    Manager.RequestChange(First, true, 6, true); // runs already
    Manager.RequestChange(First, false, 8, true);
    CHECK(Record == "-a8");
}

static void TestPartGroups(void)
{
    const auto IsSwitched = [](const char* Name, bool Shows, bool IsShown, bool CastsShadow)
    {
        PartVisibility Part;
        ApplyPartGroup(Name, 1, Shows, Part);

        return Part.m_bShown == IsShown && Part.m_bCastsShadow == CastsShadow;
    };

    CHECK(IsSwitched("base_pg001", false, false, false));
    CHECK(IsSwitched("base_pg001", true, true, true));
    CHECK(IsSwitched("base_pg001s", false, false, true));
    CHECK(IsSwitched("base_pg001_shadow", true, false, true));
    CHECK(IsSwitched("base_pg002", false, true, true)); // another group
    CHECK(IsSwitched("base", false, true, true));
}

static bool IsNear(float Value, float Expected, float Tolerance = 0.0001f)
{
    return fabsf(Value - Expected) < Tolerance;
}

static void TestTitleCamera(void)
{
    static constexpr float kAspect = 16.0f / 9.0f;
    TitleCamera Camera;
    CameraManager Cameras;
    Cameras.Add(Camera);
    Cameras.SetActive(Camera);
    Cameras.Update();

    // The numbers of docs/title_scene.md, which a separate program worked out.
    const CameraState& State = Cameras.GetState();
    CHECK(IsNear(State.m_Eye.m_X, -0.734527f) && IsNear(State.m_Eye.m_Y, 5.082444f) && IsNear(State.m_Eye.m_Z, -21.897434f));
    CHECK(IsNear(State.m_Forward.m_X, 0.073054f) && IsNear(State.m_Forward.m_Y, -0.155889f) && IsNear(State.m_Forward.m_Z, 0.985069f));

    // A light of the title at (-2.77, 0.814, -3.147): right of the middle, below it.
    const tp::K_MATH::CMatrix Clip = State.GetProjection(kAspect) * State.m_View;
    const float Point[4] = { -2.770150f, 0.813600f, -3.147240f, 1.0f };
    float Out[4] = {};

    for (int Row = 0; Row < 4; ++Row)
    {
        for (int Column = 0; Column < 4; ++Column)
        {
            Out[Row] += Clip.m_Rows[Row][Column] * Point[Column];
        }
    }

    CHECK(IsNear(Out[0] / Out[3], 0.57f, 0.01f) && IsNear(Out[1] / Out[3], -0.40f, 0.01f) && IsNear(Out[3], 18.99f, 0.01f));
    CHECK(Out[2] / Out[3] > 0.99f && Out[2] / Out[3] < 1.0f); // near the far end of the depth range, as 0.05 to 2500 makes it
}

static void TestLevel(void)
{
    // One layer, one group, one point light: the tables of docs/title_scene.md behind a BXON header.
    static uint32_t Image[] = {
        0x4E4F5842, 3, LevelData::kTypeId, 8, 12, 0x0000004C, 0, // header, the type name "L", payload at [7]
        1, 4,                                                    // one layer, right behind
        12, 1, 4,                                                // layer 12, one group, right behind
        6, 1, 4,                                                 // group 6, one record
        4,                                                       // the record, right behind
        10, 0x0C000001, 0, 0, 0, 0, 0, 0, 0, 0x3F800000,         // a point light at the origin with range 1
        0, 0, 0, 0, 0x40000000, 0,                               // black, intensity 2
    };

    const auto Read = [](size_t Size)
    {
        auto Level = std::make_unique<ResLevel>();
        Level->SetHeader(tp::fnd::HashTextPtr("test.blvl"), { reinterpret_cast<const uint8_t*>(Image), Size });
        Level->Init();

        return Level;
    };

    const std::unique_ptr<ResLevel> Whole = Read(sizeof(Image));
    const LevelData* Level = Whole->GetLevel();
    CHECK(Level != nullptr);

    if (Level != nullptr)
    {
        const LevelRecord* Record = Level->m_Layers.Get()->m_Groups.Get()->m_Records.Get()->Get();
        CHECK(Level->m_Layers.Get()->m_Id == 12 && Level->m_Layers.Get()->m_Groups.Get()->m_Id == 6);
        CHECK(Record->m_Type == LevelRecordType::PointLight);
        CHECK(static_cast<const LevelPointLight*>(Record)->m_Intensity == 2.0f);
    }

    CHECK(Read(sizeof(Image) - 4)->GetLevel() == nullptr); // the record is cut off
}

static void TestZstdVersion(void)
{
    // Retail's copy of zstd has this size built in: 2 * 80132 bytes for a window of 0 (read at 0x14090AB60).
    CHECK(ZSTD_versionNumber() == 10308);
    CHECK(ZSTD_estimateDStreamSize(0) == 160264);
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
    TestSafeHandle();
    TestCHandleMan();
    TestActorManager();
    TestCTaskManager();
    TestPartGroups();
    TestTitleCamera();
    TestLevel();
    TestZstdVersion();

    printf("libtp_tests: %d failures\n", s_Failures);

    return s_Failures;
}
