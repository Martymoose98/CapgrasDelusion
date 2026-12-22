/**
 * @brief Checks of bullets and of the player's magic, without game files. Ours. A failed check prints its line; the exit code is the number
 * of failures. What is called retail's came out of the game's own code in an emulator.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>

#include "game/ActionMagic.h"
#include "game/ActionMagicBlackHand.h"
#include "game/BulletMan.h"
#include "game/CNormalBullet.h"
#include "game/DamageMan.h"
#include "game/HitEffects.h"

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

/** @brief The numbers of the dark blast: how far it is charged, and where it aims. */
static void TestBlast(void)
{
    using Blast = snow::ActionMagicBlackBullet;

    static constexpr float kPi = std::numbers::pi_v<float>;

    snow::MagicHead Head = {};
    CHECK(Blast::CountSteps(&Head, 5.0f, -1) == 0 && Blast::CountSteps(nullptr, 5.0f, -1) == 0);
    Head.m_StepSeconds = 1.0f;
    Head.m_Steps = 7;
    CHECK(Blast::CountSteps(&Head, 0.99f, -1) == 0 && Blast::CountSteps(&Head, 3.5f, -1) == 3);
    CHECK(Blast::CountSteps(&Head, 9.0f, -1) == 7 && Blast::CountSteps(&Head, 9.0f, 4) == 4);

    CHECK(IsNear(Blast::GetAnglesOf({ 0.0f, 0.0f, 1.0f }), {}));
    CHECK(IsNear(Blast::GetAnglesOf({ 1.0f, 0.0f, 0.0f }), { 0.0f, kPi * 0.5f, 0.0f }));
    CHECK(IsNear(Blast::GetAnglesOf({ 0.0f, -1.0f, 1.0f }), { kPi * 0.25f, 0.0f, 0.0f }));

    // The matrix that is made of them looks along the direction again.
    const CVector Way = { 0.48f, -0.6f, 0.64f };
    const CVector Angles = Blast::GetAnglesOf(Way);
    const CMatrix Turned = tp::K_MATH::MakeRotationY(Angles.m_Y) * tp::K_MATH::MakeRotationX(Angles.m_X);
    CHECK(IsNear(Turned.GetColumn(tp::K_MATH::kForwardColumn), Way));

    // The file's own numbers: from 2 to 30 degrees, from 25 m to 3 m.
    const snow::GroundReach Reach = { { 0.034907f, 0.5236f }, { 25.0f, 3.0f } };
    CHECK(IsNear(Blast::GetGroundReach(Reach, 0.0f), 25.0f) && IsNear(Blast::GetGroundReach(Reach, 1.0f), 3.0f));
    CHECK(IsNear(Blast::GetGroundReach(Reach, (0.034907f + 0.5236f) * 0.5f), 14.0f));

    CHECK(IsNear(Blast::LimitYaw(1.0f, 0.2f, 0.5f), 0.7f) && IsNear(Blast::LimitYaw(0.4f, 0.2f, 0.5f), 0.4f));
    CHECK(IsNear(Blast::LimitYaw(-3.0f, 3.0f, 0.5f), -3.0f)); // round the back: only 0.28 apart
    CHECK(IsNear(Blast::LimitYaw(-2.0f, 3.0f, 0.5f), 3.5f - 2.0f * kPi));
}

/** @brief Where the lances wait round the book, and when each of them flies. */
static void TestLance(void)
{
    using Lance = snow::ActionMagicBlackLance;

    static constexpr float kPi = std::numbers::pi_v<float>;

    snow::BlackLanceSpec Spec = {};
    Spec.m_SalvoSeconds = 1.1f;
    Spec.m_Radius = 1.0f;
    Spec.m_Spread = kPi;

    // Half a circle for a full charge, to the side of the book.
    CHECK(IsNear(Lance::GetAngle(Spec, 0, true, -1.0f), 0.0f) && IsNear(Lance::GetAngle(Spec, 7, true, -1.0f), kPi));
    CHECK(IsNear(Lance::GetAngle(Spec, 7, false, -1.0f), -kPi));

    // It turns, and one after the other comes to the front: the last after 1.1 s.
    CHECK(Lance::GetAngle(Spec, 0, true, 0.0f) == 0.0f);
    CHECK(Lance::GetAngle(Spec, 1, true, 0.15f) > 0.0f && Lance::GetAngle(Spec, 1, true, 0.16f) == 0.0f);
    CHECK(Lance::GetAngle(Spec, 7, false, 1.09f) < 0.0f && Lance::GetAngle(Spec, 7, false, 1.11f) == 0.0f);

    // The one ahead is a metre behind the middle, the last one before it, and looks back.
    const CMatrix Circle = MakePlace(1.0f, 2.0f, 3.0f);
    CHECK(IsNear(Lance::GetPlace(Spec, Circle, 0.0f).GetColumn(tp::K_MATH::kTranslationColumn), { 1.0f, 2.0f, 2.0f }));
    const CMatrix Last = Lance::GetPlace(Spec, Circle, kPi);
    CHECK(IsNear(Last.GetColumn(tp::K_MATH::kTranslationColumn), { 1.0f, 2.0f, 4.0f }));
    CHECK(IsNear(Last.GetColumn(tp::K_MATH::kForwardColumn), { 0.0f, 0.0f, -1.0f }));

    // Retail's own, 0x140574270, for a middle at 1 2 3 that looks 0.2 down and 0.7 to the side.
    static constexpr struct
    {
        int32_t m_Index;
        bool m_bIsRight;
        float m_Time;
        CVector m_Place;
        CVector m_Forward;
    } kRetail[] = {
        { 1, true, -1.0f, { 0.102658f, 2.201250f, 2.607220f }, { 0.897342f, -0.201250f, 0.392780f } },
        { 2, false, -1.0f, { 1.198265f, 2.083766f, 2.023438f }, { -0.198265f, -0.083766f, 0.976563f } },
        { 1, false, 0.3f, { 0.368624f, 2.198669f, 2.250404f }, { 0.631376f, -0.198669f, 0.749596f } },
        { 2, true, 0.3f, { 0.338268f, 2.200596f, 2.277593f }, { 0.661732f, -0.200596f, 0.722407f } },
        { 7, false, 0.3f, { 1.985638f, 1.831135f, 2.998671f }, { -0.985638f, 0.168865f, 0.001329f } },
    };

    Spec.m_Roll = -3.0f / 180.0f * kPi;
    CMatrix Turned = tp::K_MATH::MakeRotationY(0.7f) * tp::K_MATH::MakeRotationX(0.2f);
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 2.0f, 3.0f });

    for (const auto& Case : kRetail)
    {
        const CMatrix Place = Lance::GetPlace(Spec, Turned, Lance::GetAngle(Spec, Case.m_Index, Case.m_bIsRight, Case.m_Time));
        CHECK(IsNear(Place.GetColumn(tp::K_MATH::kTranslationColumn), Case.m_Place));
        CHECK(IsNear(Place.GetColumn(tp::K_MATH::kForwardColumn), Case.m_Forward));
    }
}

/** @brief The hands of the book: how high it has to rise for them, how they come and go, and where a blow shows. */
static void TestHands(void)
{
    using Hand = snow::ActionMagicBlackHand;

    snow::BlackHandSpec::Size Size = {};
    Size.m_Height = 2.8f;
    Size.m_MostRise = 3.0f;
    CHECK(IsNear(Hand::GetRise(Size, 5.0f, 4.0f), 1.8f));
    CHECK(Hand::GetRise(Size, 9.0f, 4.0f) == 0.0f);            // high enough
    CHECK(IsNear(Hand::GetRise(Size, 1.0f, 4.0f), 3.0f));      // no further than that

    snow::MaterialFader Fader;
    CHECK(Fader.GetShare() == 1.0f);
    Fader.Go(0.0f, 0.0f);
    CHECK(Fader.GetShare() == 0.0f);
    Fader.Go(1.0f, 30.0f);
    CHECK(Fader.GetShare() == 0.0f);

    for (const float FramesPerSecond : { 60.0f, 240.0f })
    {
        snow::MaterialFader Copy = Fader;

        for (float Time = 0.0f; Time < 0.2499f; Time += 1.0f / FramesPerSecond)
        {
            Copy.Update(1.0f / FramesPerSecond);
        }

        CHECK(IsNear(Copy.GetShare(), 0.5f, 0.01f));
        Copy.Update(1.0f);
        CHECK(Copy.GetShare() == 1.0f);
    }
}

static void TestHitEffects(void)
{
    static constexpr CVector kAway = { 0.0f, 0.0f, 1.0f };

    DamageInfo Hit;
    Hit.m_Size = 2.0f;

    // The middle of the blow is in the ball: on its skin that way, or against the push when both are in one place.
    Hit.m_Point = { 0.5f, 1.0f, 0.0f };
    CHECK(IsNear(snow::HitEffects::FindPoint({ 0.0f, 1.0f, 0.0f }, 1.0f, Hit, kAway), { 1.0f, 1.0f, 0.0f }));
    CHECK(IsNear(snow::HitEffects::FindPoint(Hit.m_Point, 1.0f, Hit, kAway), { 0.5f, 1.0f, -1.0f }));

    // Outside of it: a part of the way, by how large the blow is, and never further than to its middle.
    Hit.m_Point = { 2.0f, 0.0f, 0.0f };
    CHECK(IsNear(snow::HitEffects::FindPoint({}, 1.0f, Hit, kAway), { 0.5f, 0.0f, 0.0f }));
    Hit.m_Size = 0.1f;
    CHECK(IsNear(snow::HitEffects::FindPoint({}, 1.0f, Hit, kAway), { 2.0f, 0.0f, 0.0f }));
}

int main(void)
{
    TestFlight();
    TestHits();
    TestShots();
    TestBlast();
    TestLance();
    TestHands();
    TestHitEffects();

    printf(s_Failures == 0 ? "all magic checks passed\n" : "%d magic checks failed\n", s_Failures);

    return s_Failures;
}
