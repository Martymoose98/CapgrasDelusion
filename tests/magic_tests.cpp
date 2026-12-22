/**
 * @brief Checks of bullets and of the player's magic, without game files. Ours. A failed check prints its line; the exit code is the number of
 * failures. What is called retail's came out of the game's own code in an emulator.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>

#include "game/BulletMan.h"
#include "game/CNormalBullet.h"
#include "game/DamageMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFrame = 1.0f / 60.0f;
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

static bool IsNear(float Left, float Right, float Most = 0.0001f) { return std::fabs(Left - Right) <= Most; }

static bool IsNear(const CVector& Left, const CVector& Right, float Most = 0.0001f)
{
    return IsNear(Left.m_X, Right.m_X, Most) && IsNear(Left.m_Y, Right.m_Y, Most) && IsNear(Left.m_Z, Right.m_Z, Most);
}

/** @brief Somebody with one ball for hits, who remembers what has hit them. */
class Dummy final : public CActor
{
public:
    explicit Dummy(const CVector& Place)
    {
        SetKind(Kind_Enemy);
        m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        m_HitRadius = 0.5f;
    }

    int32_t m_Life = 0;
    int32_t m_Hits = 0;
    int32_t m_Heard = 0;

    uint32_t GetTargets(void) const noexcept override { return Kind_Enemy; }
    void OnOwnHit(CActor&, const DamageResult&, const DamageInfo&) override { ++m_Heard; }

protected:
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t) override
    {
        m_Life += Hit.m_Life;
        ++m_Hits;
        Result.m_Flags |= DamageResult_Life;

        return true;
    }
};

/** @brief The rows 110 and 112 as far as flying goes, without sounds and effects. */
static BulletAbility MakeRow(bool IsCharged)
{
    BulletAbility Row = {};
    Row.m_Number = 1;
    Row.m_Flight = BulletAbility::Flight::Homing;
    Row.m_AimSeconds = IsCharged ? 0.0f : 0.3f;
    Row.m_AimDelay = IsCharged ? 0.08f : 0.0f;
    Row.m_TurnRate = IsCharged ? 0.2f : 0.06f;
    Row.m_Speed = IsCharged ? 75.0f : 140.0f;
    Row.m_Seconds = IsCharged ? 2.02f : 1.08f;
    Row.m_Life = IsCharged ? 8 : 12;
    Row.m_Endurance = 1;
    Row.m_Guard = 1;
    Row.m_RepeatSeconds = 1.0f;
    Row.m_Bonus = IsCharged ? 1.15f : 0.5f;
    Row.m_Size = IsCharged ? 0.6f : 0.8f;
    Row.m_LastSize = -1.0f;
    Row.m_Ring = -1.0f;
    Row.m_LastRing = -1.0f;

    for (size_t Axis = 0; Axis < 3; ++Axis)
    {
        Row.m_Extent[Axis] = 1.0f;
        Row.m_LastExtent[Axis] = 1.0f;
    }

    return Row;
}

static CMatrix MakePlace(float X, float Y, float Z)
{
    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { X, Y, Z });

    return Place;
}

/** @brief The way of both rows to a point at 10 2 20 in retail, 0x14031E730. */
static void TestFlight(void)
{
    static constexpr struct
    {
        bool m_bIsCharged;
        int32_t m_Frame;
        CVector m_Place;
    } kRetail[] = {
        { false, 1, { 0.01737427f, 1.001737f, 0.6440078f } }, { false, 10, { 0.8759884f, 1.087599f, 6.375776f } },
        { false, 20, { 3.036064f, 1.303607f, 12.45809f } },   { false, 60, { 12.99433f, 2.299433f, 36.3745f } },
        { true, 5, { 0.0f, 1.0f, 1.736111f } },               { true, 6, { 0.03331255f, 1.003331f, 2.074731f } },
        { true, 20, { 1.94553f, 1.194553f, 6.497364f } },     { true, 60, { 9.046869f, 1.904687f, 18.41212f } },
    };

    const Dummy Aim({ 10.0f, 2.0f, 20.0f });
    const BulletLook Look = {};

    for (const auto& Case : kRetail)
    {
        const BulletAbility Row = MakeRow(Case.m_bIsCharged);
        CNormalBullet Bullet(Row, Look, 4.2f, false);
        Bullet.SetStart(MakePlace(0.0f, 1.0f, 0.0f));
        Bullet.SetAim({ Aim.GetHandle(), BulletAims::kFirstTargetPoint });
        Bullet.Begin();

        for (int32_t Frame = 0; Frame < Case.m_Frame; ++Frame)
        {
            CHECK(Bullet.Update(kFrame));
        }

        CHECK(IsNear(Bullet.GetPosition(), Case.m_Place));
    }

    CHECK(IsNear(CBulletCtrl::GetWayPerFrame(140.0f), 0.64814818f, 1e-6f));
    DamageMan::GetInstance().Clear();
}

/** @brief What a bullet asks of DamageMan, the end of its life, and whom it hits. */
static void TestHits(void)
{
    DamageMan& Hits = DamageMan::GetInstance();
    const BulletLook Look = {};
    const BulletAbility Row = MakeRow(false);
    Dummy Shooter({ 0.0f, 1.0f, -5.0f });
    Dummy Target({ 0.0f, 1.0f, 3.0f });

    BulletOrder Order;
    Order.m_Number = 6;
    Order.m_Endurance = 0;

    CNormalBullet Bullet(Row, Look, 4.2f, true);
    Bullet.SetStart(MakePlace(0.0f, 1.0f, 0.0f));
    Bullet.SetShooter(Shooter.GetHandle());
    Bullet.SetTeams(CActor::Kind_Enemy);
    Bullet.SetOrder(Order);
    Bullet.Begin();
    Hits.Clear();
    Bullet.Update(kFrame);

    CHECK(Hits.GetHits().size() == 1);
    DamageInfo Hit = Hits.GetHits().front();
    CHECK(Hit.m_Life == 50 && Hit.m_Endurance == 0 && Hit.m_Guard == 4 && Hit.m_Kind == 3 && Hit.m_Number == 6);
    CHECK(Hit.m_Flags == (DamageFlag_Magic_maybe | DamageFlag_HasDirection | DamageFlag_HitsBullet));
    CHECK(IsNear(Hit.m_Size, 0.8f) && IsNear(Hit.m_Bonus, 0.5f) && Hit.IsBall());
    CHECK(Bullet.GetMaster() == &Shooter);

    // Straight on, until it touches the one before it. The shooter hears of that, and a second time nothing happens.
    CActor* const Others[] = { &Shooter, &Target };
    int32_t Frames = 1;

    while (!Bullet.HasEnded() && Frames < 60)
    {
        DamageMan::ExecuteHit(Hit, Others);
        Hits.Clear();
        Bullet.Update(kFrame);
        ++Frames;

        if (!Hits.GetHits().empty())
        {
            Hit = Hits.GetHits().front();
        }
    }

    CHECK(Target.m_Hits == 1 && Target.m_Life == 50 && Shooter.m_Heard == 1 && Shooter.m_Hits == 0);
    CHECK(Bullet.GetPosition().m_Z > 1.7f - 0.65f && Bullet.GetPosition().m_Z < 3.0f);

    // Three frames later it can go.
    int32_t After = 0;

    while (Bullet.Update(kFrame) && After < 10)
    {
        ++After;
    }

    CHECK(After == 2 || After == 1);

    // Nobody in the way: 1.08 s.
    CNormalBullet Lonely(Row, Look, 1.0f, false);
    Lonely.SetOrder({});
    int32_t Lived = 0;

    while (!Lonely.HasEnded() && Lived < 100)
    {
        Lonely.Update(kFrame);
        ++Lived;
    }

    CHECK(Lived == 65);
    Hits.Clear();
}

/** @brief The fan of the charged shot, 0x14031E560, and the cone in which somebody is found. */
static void TestShots(void)
{
    static constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;
    static constexpr float kOdd[] = { 0.0f, 30.0f, -30.0f, 60.0f, -60.0f };
    static constexpr float kEven[] = { -15.0f, 15.0f, -45.0f, 45.0f };

    for (int32_t Index = 0; Index < 5; ++Index)
    {
        CHECK(IsNear(BulletMan::GetFanAngle(Index, 5, 30.0f) * kDegreesPerRadian, kOdd[Index]));
    }

    for (int32_t Index = 0; Index < 4; ++Index)
    {
        CHECK(IsNear(BulletMan::GetFanAngle(Index, 4, 30.0f) * kDegreesPerRadian, kEven[Index]));
    }

    // Retail's second one of five, from a place that looks along x.
    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kLeftColumn, { 0.0f, 0.0f, -1.0f });
    Place.SetColumn(tp::K_MATH::kForwardColumn, { 1.0f, 0.0f, 0.0f });
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 3.0f, 4.0f, 5.0f });
    const CMatrix Turned = BulletMan::TurnAbout(Place, tp::K_MATH::kUpColumn, BulletMan::GetFanAngle(1, 5, 30.0f));
    CHECK(IsNear(Turned.GetColumn(tp::K_MATH::kForwardColumn), { 0.866025f, 0.0f, -0.5f }));
    CHECK(Turned.GetColumn(tp::K_MATH::kTranslationColumn) == Place.GetColumn(tp::K_MATH::kTranslationColumn));

    static constexpr float kCone = 10.0f; // so 5 degrees to each side
    const auto At = [](float Degrees) { return CVector{ std::sin(Degrees / kDegreesPerRadian), 0.0f, std::cos(Degrees / kDegreesPerRadian) }; };
    CHECK(BulletAims::IsInCone({ 0.0f, 0.0f, 1.0f }, At(4.9f), kCone));
    CHECK(!BulletAims::IsInCone({ 0.0f, 0.0f, 1.0f }, At(5.1f), kCone));

    const Dummy One({});
    const Dummy Other({});
    BulletAims Aims;
    CHECK(Aims.GetFor(0) == nullptr);
    Aims.Add(One, 0);
    Aims.Add(Other, 1);
    CHECK(Aims.GetFor(3)->m_Actor == Other.GetHandle() && Aims.GetFor(4)->m_Actor == One.GetHandle());
}

int main(void)
{
    TestFlight();
    TestHits();
    TestShots();

    printf(s_Failures == 0 ? "all magic checks passed\n" : "%d magic checks failed\n", s_Failures);

    return s_Failures;
}
