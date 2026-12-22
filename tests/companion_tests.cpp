/**
 * @brief Checks of what the player carries and looks at, and of who goes along, without game files. Ours. A failed check prints its line;
 * the exit code is the number of failures.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <vector>

#include "game/ActorWhiteBook.h"
#include "game/CActor.h"
#include "game/GameProgress.h"
#include "game/HeadLook.h"
#include "game/ModelParts.h"
#include "game/PlayerNeckController.h"
#include "game/PartPlace.h"
#include "game/WeaponMan.h"
#include "libtp/fnd/Hash.h"

using snow::player_neck_controller;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFrame = 1.0f / 60.0f;
static constexpr float kQuarterTurn = 0.5f * std::numbers::pi_v<float>;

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

static bool IsNear(float Value, float Expected, float Tolerance = 0.001f) { return fabsf(Value - Expected) <= Tolerance; }

static bool IsNear(const CVector& Place, float X, float Y, float Z)
{
    return IsNear(Place.m_X, X) && IsNear(Place.m_Y, Y) && IsNear(Place.m_Z, Z);
}

static snow::NeckSpec MakeNeckSpec(void)
{
    snow::NeckSpec Spec = {};
    Spec.m_MovingYaw = 0.8f;
    Spec.m_YawMax = 0.4f;
    Spec.m_YawMin = -1.0f;
    Spec.m_PitchMin = -0.2f;
    Spec.m_PitchMax = 0.3f;
    Spec.m_LeastRate = 0.1f;
    Spec.m_GreatestRate = 0.1f;
    Spec.m_LeastAngle = 0.1f;
    Spec.m_GreatestAngle = 0.3f;
    Spec.m_ReturnRate = 0.1f;

    for (snow::NeckSpec::Limit& Limit : Spec.m_Limits)
    {
        Limit = { 5.0f, 90.0f, 90.0f };
    }

    return Spec;
}

/** @brief Two seconds of looking about, as in the game: the turn first, what to look at last. */
static void LookAbout(player_neck_controller& Neck, const CActor& Self, const CMatrix& Head, bool IsMoving)
{
    for (int32_t i = 0; i < 120; ++i)
    {
        Neck.Update(kFrame, Head, IsMoving);
        Neck.Choose(kFrame, Self, Head);
    }
}

static void TestNeck(void)
{
    const snow::NeckSpec Spec = MakeNeckSpec();
    const CMatrix Head;
    const CActor Self;
    player_neck_controller Neck;
    Neck.SetSpec(&Spec);
    Neck.Reset(true);

    LookAbout(Neck, Self, Head, false);
    CHECK(!Neck.IsTurned() && Neck.GetTarget() == player_neck_controller::Target::None);

    // Straight to the left of it: as far as the neck goes, and further while walking. Up is below 0.
    Neck.SetForcedPoint(CVector{ 3.0f, 0.0f, 0.0f });
    LookAbout(Neck, Self, Head, false);
    CHECK(Neck.GetTarget() == player_neck_controller::Target::Forced && IsNear(Neck.GetYaw(), 0.4f) && IsNear(Neck.GetPitch(), 0.0f));
    LookAbout(Neck, Self, Head, true);
    CHECK(IsNear(Neck.GetYaw(), 0.8f));

    Neck.SetForcedPoint(CVector{ -3.0f, 3.0f, 3.0f });
    LookAbout(Neck, Self, Head, false);
    CHECK(IsNear(Neck.GetYaw(), -0.5f * kQuarterTurn) && IsNear(Neck.GetPitch(), -0.2f));

    Neck.SetForcedPoint(std::nullopt);
    LookAbout(Neck, Self, Head, false);
    CHECK(!Neck.IsTurned() && Neck.GetTarget() == player_neck_controller::Target::None);

    // Points of a script: the nearest of those that are near enough and not behind it.
    Neck.AddPoint(1, { 0.5f, 0.0f, 2.0f }, 0.0f);
    Neck.AddPoint(2, { 0.0f, 0.0f, -1.0f }, 0.0f);
    Neck.AddPoint(3, { -0.2f, 0.0f, 8.0f }, 10.0f);
    LookAbout(Neck, Self, Head, false);
    CHECK(Neck.GetTarget() == player_neck_controller::Target::Point && IsNear(Neck.GetYaw(), atan2f(0.5f, 2.0f), 0.002f));

    Neck.RemovePoint(1);
    Neck.Reset(true);
    LookAbout(Neck, Self, Head, false);
    CHECK(Neck.GetTarget() == player_neck_controller::Target::Point && IsNear(Neck.GetYaw(), atan2f(-0.2f, 8.0f), 0.002f));

    // Whoever has switched it off has to switch it on again.
    Neck.SetActive(player_neck_controller::Switch::Script, false, true);
    Neck.SetActive(player_neck_controller::Switch::Action, true, false);
    LookAbout(Neck, Self, Head, false);
    CHECK(!Neck.IsTurned() && Neck.GetTarget() == player_neck_controller::Target::None);
    Neck.SetActive(player_neck_controller::Switch::Script, true, false);
    LookAbout(Neck, Self, Head, false);
    CHECK(Neck.GetTarget() == player_neck_controller::Target::Point);
}

static void TestPlaces(void)
{
    snow::PlayerPart Part = {};
    Part.m_Offset[0] = 1.0f;
    Part.m_Angles[1] = 90.0f;

    // A bone that is turned a quarter about y has its x axis where the world's -z axis is.
    CMatrix Bone = tp::K_MATH::MakeRotationY(kQuarterTurn);
    Bone.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 2.0f, 0.0f });
    const CMatrix Place = snow::GetPlaceOfPart(Bone, Part);
    CHECK(IsNear(Place.GetColumn(tp::K_MATH::kTranslationColumn), 0.0f, 2.0f, -1.0f));
    CHECK(IsNear(Place.GetColumn(tp::K_MATH::kForwardColumn), 0.0f, 0.0f, -1.0f));

    CMatrix From = tp::K_MATH::MakeRotationY(3.0f);
    CMatrix To = tp::K_MATH::MakeRotationY(-3.0f);
    To.SetColumn(tp::K_MATH::kTranslationColumn, { 2.0f, 0.0f, 0.0f });
    CHECK(IsNear(snow::BlendPlaces(From, To, 0.0f).GetColumn(tp::K_MATH::kForwardColumn), sinf(3.0f), 0.0f, cosf(3.0f)));

    // The shorter way from 3 to -3 is over pi, not over 0.
    const CMatrix Middle = snow::BlendPlaces(From, To, 0.5f);
    CHECK(IsNear(Middle.GetColumn(tp::K_MATH::kForwardColumn), 0.0f, 0.0f, -1.0f));
    CHECK(IsNear(Middle.GetColumn(tp::K_MATH::kTranslationColumn), 1.0f, 0.0f, 0.0f));
}

static void TestWeapons(void)
{
    CHECK(WeaponMan::GetWeaponOfItem(1000) == 0 && WeaponMan::GetLevelOfItem(1000) == 0);
    CHECK(WeaponMan::GetWeaponOfItem(1213) == 13 && WeaponMan::GetLevelOfItem(1213) == 2);
    CHECK(WeaponMan::GetWeaponOfItem(999) == -1 && WeaponMan::GetLevelOfItem(999) == -1);
    CHECK(WeaponMan::GetWeaponOfItem(1400) == -1 && WeaponMan::GetWeaponOfItem(1099) == -1);

    // A table that says more than its file holds has no weapons.
    std::vector<uint8_t> File(sizeof(snow::WeaponSpecPackage) + sizeof(snow::WeaponSpec));
    auto* const pPackage = reinterpret_cast<snow::WeaponSpecPackage*>(File.data());
    pPackage->m_Count = 2;
    *(reinterpret_cast<int32_t*>(File.data()) + 1) = sizeof(int32_t);
    CHECK(pPackage->Get(File).empty());
    pPackage->m_Count = -1;
    CHECK(pPackage->Get(File).empty());
}

/** @brief The file of the book's numbers, with one set of places. */
struct BookFile
{
    snow::WhiteBookSpecPackage m_Spec;
    snow::BookLocationSet m_Set;
    char m_Name[8];
};

/** @brief Such a pointer counts from where it is itself. */
template <typename T>
static void Point(tp::fnd::RelPtr<T>& Pointer, const T& Target)
{
    const auto Way = static_cast<int32_t>(reinterpret_cast<const uint8_t*>(&Target) - reinterpret_cast<const uint8_t*>(&Pointer));
    memcpy(&Pointer, &Way, sizeof(Way));
}

static void Fill(BookFile& File)
{
    memcpy(File.m_Name, "usual", sizeof("usual"));
    File.m_Spec.m_Radius = 0.7f;
    File.m_Spec.m_ViewAngle = 2.0f;
    File.m_Spec.m_SetCount = 1;
    File.m_Set.m_Name.m_Hash = tp::fnd::HashText(File.m_Name);
    Point(File.m_Spec.m_DefaultSet, File.m_Name[0]);
    Point(File.m_Spec.m_Sets, File.m_Set);

    for (snow::BookLocation& Location : File.m_Set.m_ByShooting)
    {
        Location = { 0.07f, 0.42f, 1.0f, 1.5f, { 0.8f, 0.8f, -0.2f }, { 0.0f, 1.0f, 0.0f }, 0.0f, 0.0f, 1.0f, 1, 0, {} };
    }
}

/** @brief The book in a world where walls are what the test says. */
class BookWithWalls final : public snow::ActorWhiteBook
{
public:
    bool m_bLeftIsFree = true;
    bool m_bRightIsFree = true;

protected:
    bool IsFree(const CVector& Waist, const CVector& Place) const override
    {
        return Place.m_X > Waist.m_X ? m_bLeftIsFree : m_bRightIsFree;
    }

    bool IsInTheWay(const CVector& /*Waist*/, const CVector& /*Place*/) const noexcept override { return false; }
};

static void Fly(snow::ActorWhiteBook& Book, int32_t Frames)
{
    for (int32_t i = 0; i < Frames; ++i)
    {
        Book.PrepareExecute(kFrame);
        Book.Execute(kFrame);
        Book.UpdateModel(kFrame);
    }
}

static void TestBook(void)
{
    using Mode = snow::ActorWhiteBook::Mode;
    using Side = snow::ActorWhiteBook::Side;

    BookFile File = {};
    Fill(File);

    const CActor Player;
    BookWithWalls Book;
    uint8_t& HasBook = GameProgress::GetInstance().GetData().m_bHasWhiteBook;
    HasBook = 0;
    Book.SetSpec(&File.m_Spec);
    Book.OnModelSet();
    Book.Follow(Player);
    Fly(Book, 1);
    CHECK(!Book.IsPresent() && !Book.IsShown() && Book.GetMode() == Mode::Away);

    // It is there from the frame on in which the player has it, and two seconds later at rest in its place.
    HasBook = 1;
    Fly(Book, 1);
    CHECK(Book.IsShown() && Book.GetMode() == Mode::Follows);
    Fly(Book, 120);
    CHECK(Book.GetSide() == Side::Left && IsNear(Book.GetPosition(), 0.8f, 0.8f, -0.2f));

    // No room on the left, nor on the right; then on both sides again.
    Book.m_bLeftIsFree = false;
    Fly(Book, 180);
    CHECK(Book.GetSide() == Side::Right && IsNear(Book.GetPosition(), -0.8f, 0.8f, -0.2f));
    Book.m_bRightIsFree = false;
    Fly(Book, 180);
    CHECK(Book.GetSide() == Side::Above && IsNear(Book.GetPosition(), 0.0f, 1.0f, 0.0f));
    Book.m_bLeftIsFree = Book.m_bRightIsFree = true;
    Fly(Book, 1);
    CHECK(Book.GetSide() == Side::Left || Book.GetSide() == Side::Right);

    // A side that has to be kept is kept.
    Book.SetSide(Side::Left);
    Book.SetKeepsSide(true);
    Book.m_bLeftIsFree = false;
    Fly(Book, 60);
    CHECK(Book.GetSide() == Side::Left);
    Book.SetKeepsSide(false);
    Book.m_bLeftIsFree = true;

    // An action leads it somewhere else, turned round, and lets it go.
    const snow::BookLocation Ahead = { 0.1f, 0.3f, 0.2f, 1.5f, { 0.0f, 0.5f, 1.0f }, { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, 1.0f, 0, 0, {} };
    Book.Lead(&Ahead, { 0.0f, 2.0f * kQuarterTurn, 0.0f });
    CHECK(Book.GetMode() == Mode::Acts);
    Fly(Book, 180);
    CHECK(IsNear(Book.GetPosition(), 0.0f, 0.5f, 1.0f) && Book.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn).m_Z < -0.99f);
    Book.Lead(nullptr, {});
    Fly(Book, 180);
    CHECK(Book.GetMode() == Mode::Follows && IsNear(Book.GetPosition(), 0.8f, 0.8f, -0.2f));

    // A script goes before the save.
    Book.ForcePresence(false, false);
    Fly(Book, 1);
    CHECK(!Book.IsShown() && Book.GetMode() == Mode::Away);
    Book.ForcePresence(std::nullopt, false);
    Fly(Book, 1);
    CHECK(Book.IsShown());
    HasBook = 0;
}

static void TestLinear(void)
{
    tp::mot::CLinearNo Value;
    Value.m_Goal = 1.0f;
    Value.m_Step = 0.4f;
    Value.Step(1.0f);
    CHECK(IsNear(Value.m_Value, 0.4f));
    Value.Step(2.0f);
    CHECK(Value.m_Value == 1.0f);
    Value.m_Goal = -1.0f;
    Value.Step(0.5f);
    CHECK(IsNear(Value.m_Value, 0.8f));
}

/** @brief The heads of people. What they turn to is in front of a head at the origin that looks along z. */
static void TestHeads(void)
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr CMatrix kHead;

    const auto GetPlace = [](float Degrees)
    {
        const float Angle = Degrees * kRadiansPerDegree;

        return CVector{ 2.0f * sinf(Angle), 0.0f, 2.0f * cosf(Angle) };
    };

    const auto LookFor = [](HeadLook& Look, const CVector& Place, int32_t Frames)
    {
        bool Looks = true;

        for (int32_t i = 0; i < Frames; ++i)
        {
            Look.Reset(false);
            Looks = Look.LookAt(Place, HeadLook::Priority::Seen, kHead, false);
            Look.Update(kFrame);
        }

        return Looks;
    };

    HeadLook Look;

    // A tenth of the way in a frame, to the left.
    CHECK(LookFor(Look, GetPlace(30.0f), 1));
    CHECK(IsNear(Look.GetYaw(), 3.0f * kRadiansPerDegree));

    // No further than 55 degrees, and not at all for what is more than 100 degrees to the side.
    CHECK(LookFor(Look, GetPlace(90.0f), 240));
    CHECK(IsNear(Look.GetYaw(), 55.0f * kRadiansPerDegree));
    CHECK(!LookFor(Look, GetPlace(110.0f), 240));
    CHECK(fabsf(Look.GetYaw()) < 0.001f);

    // Who is led turns there all the same.
    Look.Reset(true);
    CHECK(Look.LookAt(GetPlace(110.0f), HeadLook::Priority::Script, kHead, true));

    // The more important goes first, in whatever order they come.
    CHECK(Look.LookAt(GetPlace(-30.0f), HeadLook::Priority::Seen, kHead, false));
    Look.Update(kFrame);
    CHECK(Look.GetYaw() > 0.0f && Look.GetPriority() == HeadLook::Priority::Script);

    // Only a led head takes whom it is given.
    CActor Other;
    Look.SetTarget(&Other);
    Look.KeepLooking(1.0f);
    CHECK(Look.GetLast() == nullptr);
    Look.SetLed(true);
    Look.SetTarget(&Other);
    Look.KeepLooking(1.0f);
    CHECK(Look.GetLast() == &Other);
}

/** @brief One place with two bones that share it, and files that are damaged. */
static void TestModelParts(void)
{
    struct
    {
        CcfHeader m_Header;
        CcfHeader::Number m_Number;
        CcfHeader::Part m_Part;
    } File = {};

    memcpy(File.m_Header.m_Magic, "CCF\1", sizeof(File.m_Header.m_Magic));
    File.m_Header.m_Count = 1;
    File.m_Header.m_Parts = offsetof(decltype(File), m_Part);
    File.m_Number.m_Number = ModelParts::Number_Head;

    const auto Read = [&File](size_t Size) { return ModelParts({ reinterpret_cast<const uint8_t*>(&File), Size }); };

    CHECK(Read(sizeof(File)).Find(ModelParts::Number_Head) == 0);
    CHECK(Read(sizeof(File)).Find(ModelParts::Number_LeftHand) == ModelParts::kNone);
    CHECK(Read(sizeof(File) - 1).GetCount() == 0);
    CHECK(Read(0).GetCount() == 0);

    File.m_Header.m_Parts = 0xFFFFFFFF;
    CHECK(Read(sizeof(File)).GetCount() == 0);
}

int main(void)
{
    TestHeads();
    TestModelParts();
    TestLinear();
    TestBook();
    TestNeck();
    TestPlaces();
    TestWeapons();
    printf("%d failures\n", s_Failures);

    return s_Failures;
}
