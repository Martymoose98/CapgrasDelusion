/**
 * @brief Checks of what the player carries and looks at, and of who goes along, without game files. Ours. A failed check prints its line;
 * the exit code is the number of failures.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <vector>

#include "game/CActor.h"
#include "game/LerpParameter.h"
#include "game/PlayerNeckController.h"
#include "game/PartPlace.h"
#include "game/WeaponMan.h"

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

static void TestLerpParameter(void)
{
    lerp_parameter Way(0.001f, 0.001f);
    Way.Start(0.0f, 1.0f, 1.0f, 0.25f, 0.95f, 0.1f);

    float Last = 0.0f;
    bool Grows = true;

    for (int32_t i = 0; i < 30; ++i)
    {
        Way.Step(kFrame);
        Grows = Grows && Way.GetValue() > Last;
        Last = Way.GetValue();
    }

    // The bend is the same at both ends, so half of the time is half of the way.
    CHECK(Grows && IsNear(Last, 0.5f) && Way.IsOnTheWay());

    for (int32_t i = 0; i < 120; ++i)
    {
        Way.Step(kFrame);
    }

    CHECK(Way.GetValue() == 1.0f && !Way.IsOnTheWay());

    // Without a time it goes a tenth of what is left in each frame.
    Way.Set(0.0f);
    Way.GoTo(1.0f, 0.1f);
    Way.Step(kFrame);
    CHECK(IsNear(Way.GetValue(), 0.1f));
    Way.Step(kFrame);
    CHECK(IsNear(Way.GetValue(), 0.19f));

    // No time at all is there at once.
    Way.Start(0.0f, 1.0f, 0.0f, 0.25f, 0.95f, 0.1f);
    CHECK(Way.GetValue() == 1.0f && !Way.IsOnTheWay());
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

int main(void)
{
    TestLerpParameter();
    TestNeck();
    TestPlaces();
    TestWeapons();
    printf("%d failures\n", s_Failures);

    return s_Failures;
}
