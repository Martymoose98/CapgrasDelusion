/**
 * @brief Checks of hits, damage and the numbers behind them, without game files. Ours. A failed check prints its line; the exit code is the
 * number of failures.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <span>
#include <vector>

#include "game/ActorPlayable.h"
#include "game/CActorBodyBase.h"
#include "game/CollisionWorld.h"
#include "game/CParamSetForVehicle.h"
#include "game/CPlayerParam.h"
#include "game/DamageMan.h"
#include "game/GameSaveData.h"
#include "game/ParameterSet.h"
#include "game/PlayerSpec.h"

using Param::ParameterSetAccessor;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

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

/** @brief What retail's 0x14016B5E0 answers one after the other when the chance begins at 1. Has to run first: ours begins there. */
static void TestFormula(void)
{
    static constexpr struct
    {
        int32_t m_Attack;
        int32_t m_Defence;
        uint32_t m_Flags;
        float m_Charge;
        float m_ChargeChance;
        int32_t m_Damage;
    } kRetail[] = {
        { 9, 100, 0, 0.0f, 0.0f, 0 },
        { 100, 0, 0, 0.0f, 0.0f, 98 },
        { 100, 50, 0, 0.0f, 0.0f, 38 },
        { 100, 50, DamageFlag_Middle, 0.0f, 0.0f, 47 },
        { 100, 50, DamageFlag_Heavy, 0.0f, 0.0f, 51 },
        { 100, 50, DamageFlag_Charged, 0.5f, 0.0f, 39 },
        { 100, 50, DamageFlag_ChargedMore, 2.0f, 1.0f, 57 },
        { 1000, 3000, DamageFlag_Heavy, 0.0f, 1.5f, 19 },
        { 7, 1000, 0, 0.0f, 0.0f, 0 },
        { 5000, 123, DamageFlag_Heavy | DamageFlag_Middle, 0.0f, 0.25f, 4831 },
    };

    for (const auto& Case : kRetail)
    {
        DamageInfo Hit;
        Hit.m_Flags = Case.m_Flags;
        Hit.m_Charge = Case.m_Charge;
        Hit.m_ChargeChance = Case.m_ChargeChance;

        CHECK(Param::CalcDamage(Case.m_Attack, Case.m_Defence, Hit) == Case.m_Damage);
    }
}

/** @brief The numbers of an enemy: life, guard and endurance as given, and no defence. */
static void SetNumbers(CParamSetForVehicle& Numbers, int32_t Life, int32_t Guard, int32_t Endurance)
{
    EnemyParam Source = {};
    Source.m_Level = 1;
    Source.m_Life = Life;
    Source.m_Guard = Guard;
    Source.m_Endurance = Endurance;
    Numbers.Set(Source, true);
}

/** @brief A hit whose damage is no chance. */
static DamageInfo MakePlainHit(int32_t Life, int32_t Guard, int32_t Endurance)
{
    DamageInfo Hit;
    Hit.m_Life = Life;
    Hit.m_Guard = Guard;
    Hit.m_Endurance = Endurance;
    Hit.m_Flags = DamageFlag_NoDefence;

    return Hit;
}

static DamageResult Take(ParameterSetAccessor& Numbers, const DamageInfo& Hit, bool IsGuarding)
{
    DamageResult Result;
    Result.m_pHit = &Hit;
    Param::TakeDamage(Numbers, Hit, IsGuarding, Result);

    return Result;
}

static void TestNumbers(void)
{
    CParamSetForVehicle Numbers;
    SetNumbers(Numbers, 100, 50, 30);

    // Without a guard life and endurance go, and the endurance is full again once it was empty.
    DamageResult Result = Take(Numbers, MakePlainHit(40, 10, 20), false);
    CHECK(Result.m_Flags == DamageResult_Life && Result.m_LostLife == 40 && Result.m_LostEndurance == 20 && Numbers.GetGuard() == 50);
    Result = Take(Numbers, MakePlainHit(10, 10, 20), false);
    CHECK(Result.Has(DamageResult_Staggers) && Numbers.GetEndurance() == 30 && Numbers.GetLife() == 50);

    // A guard that holds keeps both; a hit that breaks it still does no harm, unless it is much too strong for it.
    Result = Take(Numbers, MakePlainHit(40, 20, 40), true);
    CHECK(Result.m_Flags == DamageResult_GuardHeld && Numbers.GetGuard() == 30 && Numbers.GetLife() == 50);
    Result = Take(Numbers, MakePlainHit(40, 30, 40), true);
    CHECK(Result.m_Flags == DamageResult_GuardEmpty && Numbers.GetGuard() == 50 && Numbers.GetLife() == 50);
    Result = Take(Numbers, MakePlainHit(40, 75, 0), true);
    CHECK(Result.Has(DamageResult_GuardThrough) && Numbers.GetLife() == 10);

    // What never dies keeps 1.
    Numbers.SetFlag(ParameterSetAccessor::Flag_NeverDies, true);
    Result = Take(Numbers, MakePlainHit(40, 0, 0), false);
    CHECK(Result.Has(DamageResult_LifeKept) && Numbers.GetLife() == 1 && Numbers.Is(ParameterSetAccessor::Flag_Alive));

    Numbers.SetFlag(ParameterSetAccessor::Flag_NeverDies, false);
    Result = Take(Numbers, MakePlainHit(150, 0, 0), false);
    CHECK(Result.Has(DamageResult_Dead) && Result.Has(DamageResult_Crushed) && !Numbers.Is(ParameterSetAccessor::Flag_Alive));

    Numbers.SetFlag(ParameterSetAccessor::Flag_Invulnerable, true);
    CHECK(Take(Numbers, MakePlainHit(40, 0, 0), false).m_Flags == (DamageResult_Invulnerable | DamageResult_None));
    CHECK(Take(Numbers, MakePlainHit(0, 0, 0), false).m_Flags == (DamageResult_NoStrength | DamageResult_None));
}

/** @brief A table of three levels: 100, 150 and 200 of life. */
struct LevelTable
{
    static constexpr int32_t kLevels = 3;

    LevelTable(void)
    {
        memset(&m_Bytes, 0, sizeof(m_Bytes));
        const uint32_t Head[] = { kLevels, static_cast<uint32_t>(sizeof(uint32_t)) }; // counted from the second number on
        memcpy(m_Bytes, Head, sizeof(Head));

        for (int32_t Index = 0; Index < kLevels; ++Index)
        {
            snow::StatusSpecLevel Level = {};
            Level.m_Life = 100 + 50 * Index;
            Level.m_Magic = 50.0f;
            Level.m_Guard = 100;
            Level.m_Attack = 10 * (Index + 1);
            Level.m_NextLevel = 30 * (Index + 1);
            memcpy(m_Bytes + sizeof(Head) + static_cast<size_t>(Index) * sizeof(Level), &Level, sizeof(Level));
        }
    }

    const snow::StatusSpec* Get(void) const noexcept { return reinterpret_cast<const snow::StatusSpec*>(m_Bytes); }

    alignas(8) uint8_t m_Bytes[sizeof(snow::StatusSpec) + kLevels * sizeof(snow::StatusSpecLevel)];
};

static void TestPlayerNumbers(void)
{
    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();

    CPlayerParam Numbers(0, *Save);
    CHECK(Numbers.GetMaxLife() == 200 && Numbers.GetLife() == 100); // before there is a table
    Numbers.SetSpec(Levels.Get());
    CHECK(Numbers.GetMaxLife() == 100 && Save->m_Life[0] == 100 && Save->m_MagicPower[0] == 50.0f && Numbers.GetAttack() == 10);

    // Two levels at once; life is full again. Past the table there is no further one.
    Numbers.SetLife(20);
    CHECK(!Numbers.AddExperience(29) && Numbers.AddExperience(31));
    CHECK(Save->m_Level[0] == 2 && Save->m_Life[0] == 200 && Numbers.GetAttack() == 30);
    CHECK(Numbers.AddExperience(1000) == false || Save->m_Level[0] == 3);

    // The weapon counts by its level in the save.
    snow::WeaponSpec Weapon = {};
    Weapon.m_Number = 5;
    Weapon.m_Strength.m_Attack = 150;
    Weapon.m_Upgrades[0].m_Strength.m_Attack = 200;
    Numbers.SetLevel(0, true, true);
    Numbers.SetWeapon(&Weapon);
    CHECK(Numbers.GetAttack() == 15 && Save->m_Experience[0] == 0);
    Save->m_WeaponLevels[5] = 1;
    CHECK(Numbers.GetAttack() == 20);

    // On the way to ending E it is somebody else's life.
    Save->m_bIsKaineStory = 1;
    Numbers.SetLife(33);
    CHECK(Save->m_KaineLife == 33 && Save->m_Life[0] == 100);
}

static void TestShapes(void)
{
    const CMatrix Here;
    const CVector Ahead = { 0.0f, 0.0f, 3.0f };

    CHECK(DamageShape::TouchesBall(Ahead, 1.0f, {}, 2.01f) && !DamageShape::TouchesBall(Ahead, 1.0f, {}, 2.0f));
    CHECK(DamageShape::TouchesEllipsoid(Ahead, 1.0f, Here, { 0.5f, 0.5f, 2.0f }));
    CHECK(!DamageShape::TouchesEllipsoid({ 3.0f, 0.0f, 0.0f }, 1.0f, Here, { 0.5f, 0.5f, 2.0f }));

    // A shell of half a metre: who stands in its middle is not touched, nor who stands over its flat middle.
    CHECK(DamageShape::TouchesRing(Ahead, 0.2f, Here, 3.0f, { 1.0f, 1.0f, 1.0f }, 0.5f));
    CHECK(!DamageShape::TouchesRing({ 0.0f, 0.0f, 1.0f }, 0.2f, Here, 3.0f, { 1.0f, 1.0f, 1.0f }, 0.5f));
    CHECK(!DamageShape::TouchesRing({ 0.0f, 2.9f, 0.5f }, 0.2f, Here, 3.0f, { 1.0f, -0.5f, 1.0f }, 0.5f));
}

/** @brief Somebody with an enemy's numbers, who writes down what they hear. */
class Fighter final : public CActorBodyBase
{
public:
    Fighter(void)
    {
        SetKind(Kind_Enemy);
        SetParameters(&m_Numbers);
        SetNumbers(m_Numbers, 100, 50, 30);
        m_HitRadius = 0.5f;
        m_WaistOffset = { 0.0f, 1.0f, 0.0f };
    }

    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& /*Hit*/) override
    {
        m_pLastTarget = &Target;
        m_LastFlags = Result.m_Flags;
        ++m_OwnHits;
    }

    int32_t HandleMessage(const ActorMessage& Message) override
    {
        m_Kills += Message.m_Number == ActorMessage::kKilled ? 1 : 0;

        return 0;
    }

    CParamSetForVehicle m_Numbers;
    const CActor* m_pLastTarget = nullptr;
    uint32_t m_LastFlags = 0;
    int32_t m_OwnHits = 0;
    int32_t m_Kills = 0;
};

/** @brief A blow with the reach of an arm, a metre before whoever strikes. */
static DamageInfo MakeBlow(const CActor& Attacker, uint32_t Blow, uint32_t Teams)
{
    DamageInfo Hit = MakePlainHit(30, 0, 5);
    Hit.m_Attacker = Attacker.GetHandle();
    Hit.m_Blow = Blow;
    Hit.m_Teams = Teams;
    Hit.m_Point = Attacker.GetWaist() + Attacker.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);

    return Hit;
}

static void TestTwoFighters(void)
{
    Fighter Left;
    Fighter Right;
    Right.SetPosition({ 0.0f, 0.0f, 1.5f });
    CActor* const Both[] = { &Left, &Right };

    // One blow lasts for some frames and hits once; the one who strikes is not hit by it, though of the same kind.
    DamageInfo Hit = MakeBlow(Left, 1, CActor::Kind_Enemy);
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Right.m_Numbers.GetLife() == 70 && Left.m_Numbers.GetLife() == 100);
    CHECK(Left.m_pLastTarget == &Right && Left.m_LastFlags == DamageResult_Life);
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Right.m_Numbers.GetLife() == 70 && Left.m_LastFlags == DamageResult_None && Left.m_OwnHits == 2);

    // Not for these: who is of another kind, who is spared, who is too far away.
    Hit = MakeBlow(Left, 2, CActor::Kind_Player);
    DamageMan::ExecuteHit(Hit, Both);
    Hit = MakeBlow(Left, 2, CActor::Kind_Enemy);
    Hit.m_Spared = Right.GetHandle();
    DamageMan::ExecuteHit(Hit, Both);
    Hit = MakeBlow(Left, 2, CActor::Kind_Enemy);
    Hit.m_Point = Hit.m_Point + CVector{ 0.0f, 0.0f, -1.5f };
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Right.m_Numbers.GetLife() == 70 && Left.m_OwnHits == 2);

    // The target is asked whatever its kind.
    Hit = MakeBlow(Left, 2, CActor::Kind_Player);
    Hit.m_Target = Right.GetHandle();
    DamageMan::ExecuteHit(Hit, {});
    CHECK(Right.m_Numbers.GetLife() == 40);
    CHECK(std::fabs(Hit.GetPush(Right).m_Z - 1.0f) < 1e-6f && std::fabs(Hit.GetPush(Right).m_Y) < 1e-6f);

    // The numbers of blows count for each kind of hit by itself. The last one is heard by whoever struck it.
    Hit = MakeBlow(Left, 1, CActor::Kind_Enemy);
    Hit.m_Kind = 2;
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Right.m_Numbers.GetLife() == 10 && Left.m_Kills == 0);
    Hit = MakeBlow(Left, 3, CActor::Kind_Enemy);
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(!Right.IsAlive() && Left.m_Kills == 1 && (Left.m_LastFlags & DamageResult_Dead) != 0);
    Hit = MakeBlow(Left, 4, CActor::Kind_Enemy);
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Left.m_Kills == 1 && (Left.m_LastFlags & DamageResult_None) != 0);
}

/** @brief A flat square of 20 metres, its front up. */
static std::vector<uint8_t> MakeSquare(void)
{
    using namespace cgl::collision;

    static constexpr float kHalf = 10.0f;
    static constexpr uint32_t kMeshOffset = sizeof(CgoHeader) + sizeof(uint32_t);
    const CVector Corners[] = { { -kHalf, 0.0f, -kHalf }, { -kHalf, 0.0f, kHalf }, { kHalf, 0.0f, kHalf }, { kHalf, 0.0f, -kHalf } };
    const CgoTriangle Triangles[] = { { { 0, 1, 2 }, 0 }, { { 0, 2, 3 }, 0 } };

    CgoHeader Header = {};
    memcpy(Header.m_Magic, CgoHeader::kMagic, sizeof(Header.m_Magic));
    Header.m_HeaderSize = sizeof(CgoHeader);
    Header.m_MeshCount = 1;
    Header.m_MeshesOffset = sizeof(CgoHeader);
    Header.m_NameCount = 1;
    Header.m_NamesOffset = kMeshOffset + sizeof(CgoMesh) + sizeof(Corners) + sizeof(Triangles);

    CgoMesh Record = {};
    Record.m_VerticesOffset = kMeshOffset + sizeof(CgoMesh);
    Record.m_TrianglesOffset = Record.m_VerticesOffset + sizeof(Corners);
    Record.m_VertexCount = static_cast<uint16_t>(std::size(Corners));
    Record.m_TriangleCount = static_cast<uint16_t>(std::size(Triangles));
    Record.m_Bone = CgoMesh::kNone;
    Record.m_PartGroup = CgoMesh::kNone;

    std::vector<uint8_t> File(Header.m_NamesOffset + CgoHeader::kNameSize);
    memcpy(File.data(), &Header, sizeof(Header));
    memcpy(File.data() + sizeof(Header), &kMeshOffset, sizeof(kMeshOffset));
    memcpy(File.data() + kMeshOffset, &Record, sizeof(Record));
    memcpy(File.data() + Record.m_VerticesOffset, Corners, sizeof(Corners));
    memcpy(File.data() + Record.m_TrianglesOffset, Triangles, sizeof(Triangles));

    return File;
}

/** @brief One stands above a floor, the other below it. */
static void TestShield(void)
{
    Fighter Above;
    Fighter Below;
    Below.SetPosition({ 0.0f, -1.6f, 0.0f });
    CActor* const Both[] = { &Above, &Below };

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    DamageInfo Hit = MakeBlow(Above, 1, CActor::Kind_Enemy);
    Hit.m_Point = {};
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Below.m_Numbers.GetLife() == 100 && Above.m_OwnHits == 0);

    World.RemoveAll();
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Below.m_Numbers.GetLife() == 70);

    // A thing of the attacker's own is not in the way.
    World.PlaceFixed(Floor, CollisionGroup::Floor, Above.GetOwner(), nullptr);
    Hit.m_Blow = 2;
    DamageMan::ExecuteHit(Hit, Both);
    CHECK(Below.m_Numbers.GetLife() == 40);

    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The player takes hits, and for a while afterwards none. */
static void TestPlayerIsHit(void)
{
    static constexpr float kUnhittableTime = 0.9f;

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::DamageSpec Spec = {};
    Spec.m_UnhittableTime = kUnhittableTime;

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.SetDamageSpec(Spec);
    CHECK(Player.IsAlive() && (Player.GetTargets() & CActor::Kind_Enemy) != 0);

    Fighter Enemy;
    Enemy.SetPosition({ 0.0f, 0.0f, 0.2f });

    const auto Strike = [&Enemy, &Player](uint32_t Blow, uint32_t MoreFlags)
    {
        DamageInfo Hit = MakeBlow(Enemy, Blow, CActor::Kind_Player);
        Hit.m_Point = Player.GetWaist();
        Hit.m_Flags |= MoreFlags;
        CActor* const Others[] = { &Player };
        DamageMan::ExecuteHit(Hit, Others);
    };

    Strike(1, 0);
    CHECK(Save->m_Life[0] == 70 && Player.GetUnhittableTime() == kUnhittableTime);
    Strike(2, 0);
    CHECK(Save->m_Life[0] == 70);
    Strike(3, DamageFlag_HitsAlways);
    CHECK(Save->m_Life[0] == 40);

    Player.SetUnhittableTime(0.0f);
    Strike(3, 0);
    CHECK(Save->m_Life[0] == 40);
    Strike(4, 0);
    Player.SetUnhittableTime(0.0f);
    Strike(5, 0);
    CHECK(Save->m_Life[0] == 0 && !Player.IsAlive() && Enemy.m_Kills == 1);
}

static void TestDamageMan(void)
{
    static constexpr int32_t kMagic = 3;

    DamageMan& Hits = DamageMan::GetInstance();
    CHECK(Hits.MakeBlow(1) == 1 && Hits.MakeBlow(1) == 2 && Hits.MakeBlow(2) == 1);

    DamageInfo Hit;
    Hit.m_Kind = kMagic;
    CHECK(Hits.Add(Hit) && Hits.GetHits().size() == 1 && Hits.GetHits()[0].Has(DamageFlag_Magic_maybe));

    while (Hits.GetHits().size() < DamageMan::kMaxHits)
    {
        Hits.Add(Hit);
    }

    CHECK(!Hits.Add(Hit));
    Hits.Clear();
    Hits.Execute();
    CHECK(Hits.GetHits().empty());
}

int main(void)
{
    TestFormula();
    TestNumbers();
    TestPlayerNumbers();
    TestShapes();
    TestTwoFighters();
    TestShield();
    TestPlayerIsHit();
    TestDamageMan();

    printf("combat_tests: %d failures\n", s_Failures);

    return s_Failures;
}
