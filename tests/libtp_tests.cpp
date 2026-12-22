/**
 * @brief Checks of libtp that need no game files. Ours. A failed check prints its line; the exit code is the number of failures.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_estimateDStreamSize
#include <zstd.h>

#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/Text.h"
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
    Manager.Add(Scene, 3, true, tp::fwk::GameLoopTask::Group::SceneController);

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
    TestZstdVersion();

    printf("libtp_tests: %d failures\n", s_Failures);

    return s_Failures;
}
