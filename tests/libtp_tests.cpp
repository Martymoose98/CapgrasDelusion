/**
 * @brief Checks of libtp that need no game files. Ours. A failed check prints its line; the exit code is the number of failures.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>

#define ZSTD_STATIC_LINKING_ONLY // ZSTD_estimateDStreamSize
#include <zstd.h>

#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/Text.h"
#include "libtp/xon/Bxon.h"

static int32_t s_Failures = 0;

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static void Check(bool bPassed, const char* Condition, int32_t Line)
{
    if (!bPassed)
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
    TestZstdVersion();

    printf("libtp_tests: %d failures\n", s_Failures);

    return s_Failures;
}
