/**
 * @brief Checks of what the player carries and looks at, and of who goes along, without game files. Ours. A failed check prints its line;
 * the exit code is the number of failures.
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <numbers>
#include <vector>

#include "game/ActorWhiteBook.h"
#include "game/BuddyTurn.h"
#include "game/CActor.h"
#include "game/CActorPartner.h"
#include "game/DamageInfo.h"
#include "game/CPlayerParam.h"
#include "game/CollisionWorld.h"
#include "game/GameProgress.h"
#include "game/GameSaveData.h"
#include "game/HeadLook.h"
#include "game/HitStop.h"
#include "game/ModelParts.h"
#include "game/PlayerNeckController.h"
#include "game/PlayerRecovery.h"
#include "game/PlayerSpec.h"
#include "game/StatusSpec.h"
#include "game/PartPlace.h"
#include "game/PlayerInput.h"
#include "game/WayTrail.h"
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

    // Said to, it comes from somewhere else, and slowly. That holds for one time.
    static constexpr float kFar = 10.0f;
    tp::K_MATH::CMatrix Away;
    Away.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 0.0f, kFar });
    HasBook = 0;
    Fly(Book, 1);
    Book.AppearFrom(Away);
    HasBook = 1;
    Fly(Book, 1);
    CHECK(Book.IsShown() && IsNear(Book.GetPosition(), 0.0f, 0.0f, kFar));
    Fly(Book, 5);
    CHECK(Book.GetPosition().m_Z > kFar / 2.0f && Book.GetPosition().m_Z < kFar);
    Fly(Book, 300);
    CHECK(tp::K_MATH::GetLength(Book.GetPosition()) < 2.0f);
    HasBook = 0;
    Fly(Book, 1);
    HasBook = 1;
    Fly(Book, 1);
    CHECK(tp::K_MATH::GetLength(Book.GetPosition()) < 2.0f);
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

/** @brief Somebody has gone round the end of a wall at x = 0; the one behind them sees only the places before it. */
static void TestTrail(void)
{
    static constexpr float kEnd = 5.0f; // of the wall, in z
    static constexpr float kStep = 1.0f;

    const auto IsBetween = [](const CVector& From, const CVector& To)
    {
        const float Part = From.m_X / (From.m_X - To.m_X);

        return From.m_X * To.m_X < 0.0f && From.m_Z + (To.m_Z - From.m_Z) * Part < kEnd;
    };

    const CVector Behind = { -3.0f, 0.0f, 0.0f };
    WayTrail Trail;
    Trail.Begin(Behind);
    CHECK(!Trail.Add(Behind, kStep));

    for (float Z = 1.0f; Z <= 6.0f; Z += kStep)
    {
        CHECK(Trail.Add({ -3.0f, 0.0f, Z }, 0.5f));
    }

    const CVector There = { 3.0f, 0.0f, 0.0f };
    CHECK(Trail.Add({ 3.0f, 0.0f, 6.0f }, 0.5f));
    CHECK(Trail.Add(There, 0.5f));

    CVector Target = { -3.0f, 0.0f, 4.0f };
    CHECK(Trail.Find(Behind, 0.0f, Target, IsBetween) == WayTrail::Way::Straight);
    CHECK(Target.m_Z == 4.0f);

    Target = There;
    CHECK(Trail.Find(Behind, 0.0f, Target, IsBetween) == WayTrail::Way::ByPlace);
    CHECK(Target.m_X == -3.0f || Target.m_Z == 6.0f);

    Target = There;
    CHECK(Trail.Find(Behind, 0.0f, Target, [](const CVector&, const CVector&) { return true; }) == WayTrail::Way::None);

    CHECK(Trail.FindNearest({ 3.0f, 0.0f, 0.5f }, 2.0f) == WayTrail::kPlaces - 1);
}

/** @brief Kaine without a model and without a level: when she follows and when she stays. */
/** @brief Four corners each, seen from the front against the clock. */
using Square = std::array<CVector, 4>;

/** @brief Level ground of twenty metres in width, its front up. */
static Square MakeGround(float Height, float FromZ, float ToZ)
{
    static constexpr float kHalf = 10.0f;

    return { { { -kHalf, Height, FromZ }, { -kHalf, Height, ToZ }, { kHalf, Height, ToZ }, { kHalf, Height, FromZ } } };
}

/** @brief A wall that stops who comes along z. */
static Square MakeWall(float Z, float Top, float FromX, float ToX)
{
    return { { { FromX, 0.0f, Z }, { FromX, Top, Z }, { ToX, Top, Z }, { ToX, 0.0f, Z } } };
}

/** @brief Puts squares into the collision, by a file as the game's levels have it. */
static void Place(const std::vector<Square>& Squares, CollisionGroup Group)
{
    using namespace cgl::collision;

    static constexpr uint32_t kMeshOffset = sizeof(CgoHeader) + sizeof(uint32_t);
    std::vector<CgoTriangle> Triangles;

    for (size_t Index = 0; Index < Squares.size(); ++Index)
    {
        const auto First = static_cast<uint16_t>(Index * Square().size());
        Triangles.push_back({ { First, static_cast<uint16_t>(First + 1), static_cast<uint16_t>(First + 2) }, 0 });
        Triangles.push_back({ { First, static_cast<uint16_t>(First + 2), static_cast<uint16_t>(First + 3) }, 0 });
    }

    const size_t CornerBytes = Squares.size() * sizeof(Square);
    const size_t TriangleBytes = Triangles.size() * sizeof(CgoTriangle);

    CgoMesh Record = {};
    Record.m_VerticesOffset = kMeshOffset + sizeof(CgoMesh);
    Record.m_TrianglesOffset = static_cast<uint32_t>(Record.m_VerticesOffset + CornerBytes);
    Record.m_VertexCount = static_cast<uint16_t>(Squares.size() * Square().size());
    Record.m_TriangleCount = static_cast<uint16_t>(Triangles.size());
    Record.m_Bone = CgoMesh::kNone;
    Record.m_PartGroup = CgoMesh::kNone;

    CgoHeader Header = {};
    memcpy(Header.m_Magic, CgoHeader::kMagic, sizeof(Header.m_Magic));
    Header.m_HeaderSize = sizeof(CgoHeader);
    Header.m_MeshCount = 1;
    Header.m_MeshesOffset = sizeof(CgoHeader);
    Header.m_NameCount = 1;
    Header.m_NamesOffset = static_cast<uint32_t>(Record.m_TrianglesOffset + TriangleBytes);

    std::vector<uint8_t> File(Header.m_NamesOffset + CgoHeader::kNameSize);
    memcpy(File.data(), &Header, sizeof(Header));
    memcpy(File.data() + sizeof(Header), &kMeshOffset, sizeof(kMeshOffset));
    memcpy(File.data() + kMeshOffset, &Record, sizeof(Record));
    memcpy(File.data() + Record.m_VerticesOffset, Squares.data(), CornerBytes);
    memcpy(File.data() + Record.m_TrianglesOffset, Triangles.data(), TriangleBytes);

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Meshes = World.Load(File);
    World.PlaceFixed(Meshes, Group, {}, nullptr);
}

/** @brief One frame of hers with the level, as the list of actors has it. */
static void GoOn(CActorPartner& Partner, uint32_t Frame)
{
    Partner.PrepareExecute(kFrame);
    Partner.Execute(kFrame);
    Partner.CollideWithLevel(kFrame, Frame);
    Partner.ApplyWay();
}

/** @brief Edges, jumps, and what is in the way. */
static void TestKaineOnTheWay(void)
{
    using State = CActorPartner::State;

    static constexpr float kPush = 0.1f;
    static constexpr uint32_t kFrames = 240;
    const CVector Ahead = { 0.0f, 0.0f, kPush };
    CollisionWorld& World = CollisionWorld::GetInstance();

    CActor Player;
    CMatrix Start;

    // At an edge with nothing below she is held, dips half a metre, and jumps: back to the last place that she knew.
    {
        Place({ MakeGround(0.0f, -10.0f, 3.0f) }, CollisionGroup::Floor);
        CActorKaine Kaine;
        Kaine.PlaceAt(Start, true);
        Kaine.Accompany(Player);

        uint32_t Frame = 0;

        for (; Frame < kFrames && Kaine.GetState() != State::Jump; ++Frame)
        {
            Kaine.SetNextWay(Ahead);
            GoOn(Kaine, Frame);
        }

        CHECK(Kaine.GetPosition().m_Z > 2.8f && Kaine.GetPosition().m_Z <= 3.0f);
        CHECK(Kaine.GetPosition().m_Y < -0.5f && Kaine.GetPosition().m_Y > -1.0f);

        for (; Frame < 2 * kFrames && Kaine.GetState() == State::Jump; ++Frame)
        {
            GoOn(Kaine, Frame);
        }

        CHECK(Kaine.GetState() != State::Jump && IsNear(Kaine.GetPosition().m_Y, 0.0f, 0.01f) && Kaine.GetPosition().m_Z < 1.0f);
        World.RemoveAll();
    }

    // Who has lost the ground jumps to where there is some, and lands.
    {
        Place({ MakeGround(-5.2f, 0.0f, 40.0f) }, CollisionGroup::Floor);
        CActorKaine Kaine;
        Kaine.PlaceAt(Start, false);
        Kaine.Accompany(Player);
        GoOn(Kaine, 0);
        CHECK(Kaine.GetState() == State::Jump);

        float Highest = 0.0f;
        uint32_t Frame = 1;

        for (; Frame < kFrames && Kaine.GetState() == State::Jump; ++Frame)
        {
            GoOn(Kaine, Frame);
            Highest = std::max(Highest, Kaine.GetPosition().m_Y);
        }

        CHECK(Frame < kFrames && Highest > 1.0f);
        CHECK(IsNear(Kaine.GetPosition().m_Y, -5.2f, 0.05f) && Kaine.GetPosition().m_Z > 1.5f);
        World.RemoveAll();
    }

    // Against a wall, once she has gone after the player for a second: before that she only slides along.
    const auto Push = [&Ahead](CActorKaine& Kaine)
    {
        static constexpr uint32_t kWaits = 110;

        Kaine.PlaceAt(CMatrix(), true);
        uint32_t Frame = 0;

        for (; Frame < kFrames && Kaine.GetState() != State::Jump && Kaine.GetState() != State::Roll; ++Frame)
        {
            Kaine.SetNextWay(Frame < kWaits ? CVector{} : Ahead);
            GoOn(Kaine, Frame);
        }

        const State Found = Kaine.GetState();

        for (; Frame < 2 * kFrames && Kaine.GetState() == Found; ++Frame)
        {
            GoOn(Kaine, Frame);
        }

        return Found;
    };

    // Up to her knees: she jumps over it.
    {
        Place({ MakeGround(0.0f, -10.0f, 40.0f) }, CollisionGroup::Floor);
        Place({ MakeWall(2.0f, 0.7f, -10.0f, 10.0f) }, CollisionGroup::Wall);
        Player.SetPosition({ 0.0f, 1.0f, 12.0f }); // it has no waist: this is where it would be
        CActorKaine Kaine;
        Kaine.Accompany(Player);
        CHECK(Push(Kaine) == State::Jump);
        CHECK(Kaine.GetState() == State::Follow && Kaine.GetPosition().m_Z > 3.0f && IsNear(Kaine.GetPosition().m_Y, 0.0f, 0.01f));
        World.RemoveAll();
    }

    // Only her shoulder is in the way: she rolls past it, straight to the player.
    {
        Place({ MakeGround(0.0f, -10.0f, 40.0f) }, CollisionGroup::Floor);
        Place({ MakeWall(2.0f, 4.0f, -10.0f, -0.3f) }, CollisionGroup::Wall);
        Player.SetPosition({ 0.0f, 2.5f, 8.0f });
        CActorKaine Kaine;
        Kaine.Accompany(Player);
        CHECK(Push(Kaine) == State::Roll);
        CHECK(Kaine.GetState() == State::Follow && IsNear(Kaine.GetPosition().m_Z, 8.0f, 0.1f) &&
              IsNear(Kaine.GetPosition().m_Y, 0.0f, 0.01f));
        World.RemoveAll();
    }

    // Beside a wall she slides along: not into it, and not much slower.
    {
        Place({ MakeGround(0.0f, -10.0f, 40.0f) }, CollisionGroup::Floor);
        Place({ MakeWall(2.0f, 4.0f, -10.0f, 10.0f) }, CollisionGroup::Wall);
        CActorKaine Kaine;
        Kaine.PlaceAt(CMatrix(), true);

        for (uint32_t Frame = 0; Frame < 60; ++Frame)
        {
            Kaine.SetWay({ 0.1f, 0.0f, 0.05f });
            Kaine.CollideWithLevel(kFrame, Frame);
            Kaine.ApplyWay();
        }

        CHECK(Kaine.GetPosition().m_Z > 1.4f && Kaine.GetPosition().m_Z < 1.5f && Kaine.GetPosition().m_X > 4.5f);
        World.RemoveAll();
    }
}

static void TestKaine(void)
{
    using State = CActorPartner::State;

    Place({ MakeGround(0.0f, -40.0f, 40.0f) }, CollisionGroup::Floor);

    CActor Player;
    CActorKaine Kaine;
    Kaine.PlaceAt(CMatrix(), false);

    const auto Wait = [&Kaine](int32_t Frames)
    {
        for (int32_t i = 0; i < Frames; ++i)
        {
            Kaine.Execute(kFrame);
        }
    };

    Kaine.Accompany(Player);
    Wait(30);
    CHECK(Kaine.GetState() == State::Stay);

    // Further than five metres: she comes, once she has stood for a moment.
    Player.SetPosition({ 0.0f, 0.0f, 12.0f });
    Wait(20);
    CHECK(Kaine.GetState() == State::Follow);

    // And stays again when he comes to her.
    Player.SetPosition({ 0.0f, 0.0f, 1.0f });
    Wait(1);
    CHECK(Kaine.GetState() == State::Stay);

    // A script turns her, twice as fast as she turns by herself, and hears when she is done.
    bool IsDone = false;
    Kaine.DoForScript({ .m_Kind = snow::ScriptAction::Kind::Look, .m_Yaw = kQuarterTurn, .m_OnDone = [&IsDone](void) { IsDone = true; } });
    Wait(10);
    CHECK(!IsDone && Kaine.IsLedByScript());
    Wait(120);
    CHECK(IsDone);
    CHECK(fabsf(Kaine.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn).m_X - 1.0f) < 0.001f);

    Kaine.DoForScript({});
    CHECK(!Kaine.IsLedByScript() && Kaine.GetState() == State::Stay);

    CollisionWorld::GetInstance().RemoveAll();
}

/** @brief One level, with the numbers of the player's first one. */
struct FirstLevel
{
    snow::StatusSpec m_Spec;
    snow::StatusSpecLevel m_Level;
};

/** @brief The numbers are what the game's own function gives for the same level, in an emulator. */
static void TestRecovery(void)
{
    alignas(8) uint8_t Bytes[sizeof(FirstLevel)] = {};
    auto& First = *reinterpret_cast<FirstLevel*>(Bytes);
    First.m_Spec.m_Count = 1;
    const auto Offset = static_cast<int32_t>(offsetof(FirstLevel, m_Level) - offsetof(snow::StatusSpec, m_Levels));
    memcpy(&First.m_Spec.m_Levels, &Offset, sizeof(Offset));
    First.m_Level.m_Life = 100;
    First.m_Level.m_LifeRecovery = { 0.0f, 1.0f, 2.0f, 1.0f, 0.0f };
    First.m_Level.m_Magic = 50.0f;
    First.m_Level.m_MagicRecovery = { 11.0f, 1.0f, 2.0f, 1.0f, 2.0f };
    First.m_Level.m_Guard = 100;
    First.m_Level.m_GuardRecovery = { 10.0f, 1.0f, 2.0f, 1.0f, 0.0f };
    First.m_Level.m_MagicShareAfterSpent = 0.15f;

    auto Save = std::make_unique<GameSaveData>();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(&First.m_Spec);
    Numbers.SetLife(50);
    Numbers.SetMagic(0.0f);
    Numbers.SetGuard(0);

    snow::PlayerRecovery Recovery;
    Recovery.SetSpent();
    int32_t Frame = 0;
    const auto Go = [&](int32_t To, bool IsMagicFree)
    {
        for (; Frame < To; ++Frame)
        {
            Recovery.Update(kFrame, Numbers, First.m_Level, true, IsMagicFree);
        }
    };

    Go(61, true);
    CHECK(Numbers.GetMagic() == 0.0f && Numbers.GetGuard() == 0);
    Go(62, true);
    CHECK(IsNear(Numbers.GetMagic(), 0.1833333f, 1e-6f));
    Go(90, true);
    CHECK(IsNear(Numbers.GetMagic(), 4.820872f, 1e-5f) && Numbers.GetGuard() == 4);
    Go(108, true);
    CHECK(Recovery.IsSpent());
    Go(109, true);
    CHECK(!Recovery.IsSpent());
    Go(300, true);
    CHECK(IsNear(Numbers.GetMagic(), 23.38512f, 1e-4f) && Numbers.GetGuard() == 28);
    Go(1200, true);
    CHECK(Numbers.GetMagic() == 50.0f && Numbers.GetGuard() == 68 && Numbers.GetLife() == 50);

    // Whoever holds a magic gets nothing back, and then waits for the pause again.
    Numbers.SetMagic(10.0f);
    Go(1300, false);
    Go(1360, true);
    CHECK(Numbers.GetMagic() == 10.0f);
    Go(1363, true);
    CHECK(Numbers.GetMagic() > 10.0f);
}

/** @brief What lies on the four buttons. */
static void TestMagicSlots(void)
{
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.GetData() = GameSaveData();
    const auto Has = [&Progress](int32_t A, int32_t B, int32_t C, int32_t D)
    {
        return Progress.GetMagicSlot(0) == A && Progress.GetMagicSlot(1) == B && Progress.GetMagicSlot(2) == C &&
               Progress.GetMagicSlot(3) == D;
    };

    Progress.SetDefaultMagicSlots();
    CHECK(Has(0, 3, 1, 2));
    Progress.KeepMagicSlots();
    Progress.SetMagicSlot(0, 6);
    Progress.SetMagicSlot(1, 11); // one of Kaine's
    Progress.SetMagicSlot(4, 5);
    CHECK(Has(6, 3, 1, 2));
    Progress.ClearMagicSlots();
    CHECK(Has(0, 0, 1, 2));
    Progress.RestoreMagicSlots();
    CHECK(Has(0, 3, 1, 2));
}

/** @brief Who goes along instead of being played, and whoever is played instead: whose weapon, whose life, whose picture. */
static void TestSwitching(void)
{
    static constexpr int32_t kLife = 40;
    static constexpr int32_t kHerLife = 25;

    // A weapon that is always the same one, and that of the save.
    GameSaveData& Data = GameProgress::GetInstance().GetData();
    Data.m_Weapon = 3;
    CHECK(WeaponMan(WeaponMan::kKaineWeapon).GetCarried() == WeaponMan::kKaineWeapon && WeaponMan().GetCarried() == 3);

    // The gauge and the scripts ask for the life of whoever is played.
    Data.m_Life[0] = kLife;
    Data.m_Life[1] = kHerLife;
    CHECK(GameProgress::GetInstance().GetLife() == kLife);
    CPlayerParam::SetPlayed(1);
    CHECK(GameProgress::GetInstance().GetLife() == kHerLife && &CPlayerParam::GetPlayed() == &CPlayerParam::Get(1));
    CPlayerParam::SetPlayed(0);
    CHECK(&CPlayerParam::GetPlayed() == &CPlayerParam::Get(0));

    // A blow of who goes along does not stop the clock.
    snow::HitStop& Stop = snow::HitStop::GetInstance();
    snow::HitStopSpec Spec = {};
    Spec.m_Seconds = 0.1f;
    Spec.m_OtherSeconds = 0.1f;
    Spec.m_bAlways = 1;
    Stop.Clear();

    {
        const snow::BuddyTurn Turn;
        Stop.Start(Spec, nullptr);
        CHECK(snow::BuddyTurn::IsOn() && Stop.GetRate() == 1.0f);
    }

    CHECK(!snow::BuddyTurn::IsOn());
    Stop.Start(Spec, nullptr);
    CHECK(Stop.GetRate() < 1.0f);
    Stop.Clear();

    // The stick for a way is the one that leads there, wherever the camera looks, but for an axis that is out by less than a twentieth.
    static constexpr float kDeadZone = 0.051f;

    for (const float Yaw : { 0.0f, 0.7f, 2.5f, -1.9f })
    {
        const tp::K_MATH::CMatrix Camera = tp::K_MATH::MakeRotationY(Yaw);
        const CVector Way = { 0.6f, 0.0f, -0.8f };
        const CVector Back = snow::TurnByCamera(Camera, snow::FindStick(Camera, Way * 7.0f));
        CHECK(tp::K_MATH::GetLength(tp::K_MATH::GetDirection(Back) - Way) < kDeadZone);
    }
}

/** @brief A fight mode of her own: whom she strikes, what a script allows, and that she takes hits and never dies of them. */
static void TestFightMode(void)
{
    using Mode = CActorPartner::FightMode;
    using State = CActorPartner::State;

    static constexpr int32_t kLevel = 6;
    static constexpr int32_t kHits = 400;

    CActor Player;
    Player.SetKind(CActor::Kind_Player);
    CActorKaine Kaine;
    Kaine.Accompany(Player);
    CHECK(Kaine.GetFightMode() == Mode::WithPlayer && Kaine.GetTargets() == CActor::Kind_Enemy && Kaine.GetParameters() == nullptr);

    Kaine.SetFightMode(Mode::Own);
    Kaine.SetFixedLevel(kLevel);
    Param::ParameterSetAccessor& Numbers = *Kaine.GetParameters();
    Numbers.SetMaxLife(1000);
    Numbers.SetLife(1000);
    CHECK((Kaine.GetKind() & CActor::Kind_Enemy) != 0 && Kaine.GetTargets() == CActor::Kind_Player && Numbers.GetLevel() == kLevel);

    // The first part is as long as a script forbids magic and she has nearly all of her life.
    CHECK(!Kaine.IsInFirstPart());
    Kaine.SetMayUseMagic(false);
    CHECK(Kaine.IsInFirstPart());
    Numbers.SetLife(900);
    CHECK(!Kaine.IsInFirstPart() && IsNear(Kaine.GetLifeShare(), 0.9f, 0.0001f));

    Kaine.StartBlows(0, 99);
    CHECK(Kaine.GetState() == State::Strike && Kaine.GetBlow() == 0);
    Kaine.SetMayUseMagic(true);

    // There is no floor to step to, so every hit that she does not guard meets her.
    for (int32_t Index = 1; Index <= kHits; ++Index)
    {
        DamageInfo Hit;
        Hit.m_Life = 50;
        Hit.m_Blow = static_cast<uint32_t>(Index);
        Hit.m_Attacker = Player.GetHandle();
        DamageResult Result;
        Kaine.TakeHit(Hit, Result, 0);
    }

    CHECK(Numbers.GetLife() == 1 && Kaine.IsAlive() && Kaine.GetState() == State::Thrown);

    Kaine.SetFightMode(Mode::WithPlayer);
    CHECK((Kaine.GetKind() & CActor::Kind_Companion) != 0 && Kaine.GetParameters() == nullptr && Kaine.GetState() == State::Stay);
}

int main(void)
{
    TestSwitching();
    TestTrail();
    TestKaine();
    TestKaineOnTheWay();
    TestRecovery();
    TestFightMode();
    TestMagicSlots();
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
