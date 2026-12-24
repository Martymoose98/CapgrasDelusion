/**
 * @brief Checks of hits, damage and the numbers behind them, without game files. Ours. A failed check prints its line; the exit code is the
 * number of failures.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <numbers>
#include <span>
#include <string_view>
#include <vector>

#include "ActionFile.h"
#include "game/ActionCancel.h"
#include "game/ActionMarkerRings.h"
#include "game/ActionMarkers.h"
#include "game/ActionTargetMarkers.h"
#include "game/ActionTargets.h"
#include "game/ActorKinds.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/AttackKey.h"
#include "game/BattleSense.h"
#include "game/BladeTrail.h"
#include "game/BattleStatus.h"
#include "game/CActorBodyBase.h"
#include "game/CActorBox.h"
#include "game/CActorCasketBox.h"
#include "game/CActorDoor.h"
#include "game/CActorDamageDummy.h"
#include "game/CActorGiant.h"
#include "game/CActorGretel.h"
#include "game/CActorHansel.h"
#include "game/CActorSmallman.h"
#include "game/CActorVehicle.h"
#include "game/CCamera.h"
#include "game/CParamSetForVehicle.h"
#include "game/CPlayerParam.h"
#include "game/CStateBattlePatrol.h"
#include "game/CameraLever.h"
#include "game/CollisionWorld.h"
#include "game/DamageMan.h"
#include "game/FightCommands.h"
#include "game/GameSaveData.h"
#include "game/GameSpeed.h"
#include "game/GuardWalk.h"
#include "game/HitBlood.h"
#include "game/HitStop.h"
#include "game/Ladders.h"
#include "game/PadShakes.h"
#include "game/ParameterSet.h"
#include "game/PlaceMover.h"
#include "game/PlayableManager.h"
#include "game/PlayerCollar.h"
#include "game/PlayerSpec.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ShineAreas.h"
#include "game/StateMessages.h"
#include "game/TalkGestures.h"
#include "game/TargetFinder.h"
#include "game/TargetMarker.h"
#include "game/WeaponSpec.h"
#include "libtp/math/VectorMath.h"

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

/** @brief A command that raises a flag, and nothing more. */
static ActionFile::Command Raise(snow::command::RaiseFlag::Flag Which)
{
    snow::command::RaiseFlag Command = {};
    Command.m_Type = snow::command::RaiseFlag::kType;
    Command.m_Flag = Which;
    ActionFile::Command Bytes(sizeof(Command));
    memcpy(Bytes.data(), &Command, sizeof(Command));

    return Bytes;
}

/** @brief What retail's 0x14016B5E0 answers one after the other when the chance begins at 1. Has to run first: ours begins there. */
static void TestFormula(void)
{
    static constexpr struct
    {
        int32_t m_Attack;
        int32_t m_Defence;
        uint32_t m_Flags;
        float m_ThrowForce;
        float m_Bonus;
        int32_t m_Damage;
    } kRetail[] = {
        { 9, 100, 0, 0.0f, 0.0f, 0 },
        { 100, 0, 0, 0.0f, 0.0f, 98 },
        { 100, 50, 0, 0.0f, 0.0f, 38 },
        { 100, 50, DamageFlag_Middle, 0.0f, 0.0f, 47 },
        { 100, 50, DamageFlag_Heavy, 0.0f, 0.0f, 51 },
        { 100, 50, DamageFlag_Throws, 0.5f, 0.0f, 39 },
        { 100, 50, DamageFlag_ThrowsFar, 2.0f, 1.0f, 57 },
        { 1000, 3000, DamageFlag_Heavy, 0.0f, 1.5f, 19 },
        { 7, 1000, 0, 0.0f, 0.0f, 0 },
        { 5000, 123, DamageFlag_Heavy | DamageFlag_Middle, 0.0f, 0.25f, 4831 },
    };

    for (const auto& Case : kRetail)
    {
        DamageInfo Hit;
        Hit.m_Flags = Case.m_Flags;
        Hit.m_ThrowForce = Case.m_ThrowForce;
        Hit.m_Bonus = Case.m_Bonus;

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

    // For somebody beaten the level comes a frame later, when the player looks after it.
    Numbers.SetLevel(0, true, true);
    CHECK(!Numbers.AddExperience(31, false) && Save->m_Level[0] == 0 && Save->m_Experience[0] == 31);
    CHECK(Numbers.LevelUp() && Save->m_Level[0] == 1 && !Numbers.LevelUp());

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

    // While a script holds the level down, blows are those of that level with a new weapon; a lower one stays as it is.
    Numbers.SetLevel(2, true, true);
    CHECK(Numbers.GetAttack() == 60);
    CPlayerParam::SetLevelCap(0);
    CHECK(Numbers.GetAttack() == 15 && Numbers.GetLevel() == 2 && Numbers.GetMaxLife() == 200);
    CPlayerParam::SetLevelCap(2);
    CHECK(Numbers.GetAttack() == 45);
    CPlayerParam::SetLevelCap(CPlayerParam::kNoCap);
    CHECK(Numbers.GetAttack() == 60);
    Numbers.SetLevel(0, true, true);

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

/** @brief A box of two metres: its sides and its corners, straight and turned by an eighth, for a ball and for something longer. */
static void TestHitBoxes(void)
{
    static constexpr CVector kHalves = { 1.0f, 1.0f, 1.0f };
    static constexpr CVector kBall = { 0.5f, 0.5f, 0.5f };

    const CMatrix Box;
    CMatrix Hit;
    const auto Touches = [&Hit](const CMatrix& Which, const CVector& Place, const CVector& Axes)
    {
        Hit.SetColumn(tp::K_MATH::kTranslationColumn, Place);

        return DamageShape::TouchesBox(Which, kHalves, Hit, Axes);
    };

    CHECK(Touches(Box, {}, kBall) && Touches(Box, { 1.49f, 0.9f, 0.0f }, kBall) && !Touches(Box, { 1.51f, 0.0f, 0.0f }, kBall));

    // Beyond a corner, half a metre from it.
    const float Reach = 1.0f + 0.5f / std::numbers::sqrt3_v<float>;
    CHECK(Touches(Box, { Reach - 0.01f, Reach - 0.01f, Reach - 0.01f }, kBall));
    CHECK(!Touches(Box, { Reach + 0.01f, Reach + 0.01f, Reach + 0.01f }, kBall));

    const CMatrix Turned = tp::K_MATH::MakeTransform({}, tp::K_MATH::MakeRotation({ 0.0f, std::numbers::pi_v<float> / 4.0f, 0.0f }), 1.0f);
    const float Edge = std::numbers::sqrt2_v<float> + 0.5f;
    CHECK(Touches(Turned, { Edge - 0.01f, 0.0f, 0.0f }, kBall) && !Touches(Turned, { Edge + 0.01f, 0.0f, 0.0f }, kBall));

    // Two metres long, and thin.
    static constexpr CVector kLong = { 0.1f, 0.1f, 2.0f };
    CHECK(Touches(Box, { 0.0f, 0.0f, 2.99f }, kLong) && !Touches(Box, { 1.2f, 0.0f, 0.0f }, kLong));
}

/** @brief One blow breaks a crate, however weak it is; it has to touch it, and with the next frame there is none. */
static void TestCrate(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    ActorMan& Actors = ActorMan::GetInstance();
    DamageMan& Hits = DamageMan::GetInstance();
    Hits.Clear();

    EnemyParam Row = {};
    Row.m_Life = 1;
    Row.m_DropItem_maybe = -1;
    auto* const pCrate = static_cast<CActorCasketBox*>(Actors.Create(ActorMan::ClassNumber::CrateSmall, {}));
    pCrate->GetNumbers().Set(Row, true);
    pCrate->SetParameters(&pCrate->GetNumbers());
    CHECK(pCrate->GetHitBallCount() == 0 && pCrate->GetAimPointCount() == 0 && pCrate->GetWaist().m_Y == 0.5f);

    const auto Strike = [&Hits](const CVector& Place)
    {
        DamageInfo Blow;
        Blow.m_Blow = Hits.MakeBlow(Blow.m_Kind);
        Blow.m_Teams = CActor::Kind_Enemy;
        Blow.m_Reach = DamageInfo::Reach::Near;
        Blow.m_Flags = DamageFlag_InWorld;
        Blow.m_Point = Place;
        Blow.m_Size = 0.2f;
        Blow.m_Extent = { 1.0f, 1.0f, 1.0f };
        Hits.Add(Blow);
        Hits.Execute();
        Hits.Clear();
    };

    Strike({ 0.0f, 0.5f, 0.8f });
    CHECK(!pCrate->IsBroken() && pCrate->IsAlive() && pCrate->ExecuteFourth(kSeconds));
    Strike({ 0.4f, 0.5f, 0.6f });
    CHECK(pCrate->IsBroken() && !pCrate->IsAlive() && !pCrate->ExecuteFourth(kSeconds));

    Actors.DeleteAll();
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
        m_GuardedInTime += Message.m_Number == ActorMessage::kGuardedInTime ? 1 : 0;

        return 0;
    }

    CParamSetForVehicle m_Numbers;
    const CActor* m_pLastTarget = nullptr;
    uint32_t m_LastFlags = 0;
    int32_t m_OwnHits = 0;
    int32_t m_Kills = 0;
    int32_t m_GuardedInTime = 0;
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

/** @brief The player takes hits, but none while an action keeps them away. */
static void TestPlayerIsHit(void)
{
    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::DamageSpec Spec = {};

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
    CHECK(Save->m_Life[0] == 70 && Player.GetUnhittableTime() == 0.0f);

    // An action that lets no hit through.
    snow::command::DamageHitStatus Status = {};
    Player.GetHitStatus().Set(Status);
    Strike(2, 0);
    CHECK(Save->m_Life[0] == 70);
    Strike(3, DamageFlag_HitsAlways);
    CHECK(Save->m_Life[0] == 40);

    // The hit has begun a new state, and with that the answer was gone.
    CHECK(Player.GetHitStatus().Get() == snow::HitAnswer_All);
    Strike(3, 0);
    CHECK(Save->m_Life[0] == 40);
    Strike(4, 0);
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

/** @brief The names of blows are those of the lists in the action files. */
static void TestAttackKeys(void)
{
    using snow::AttackKey;

    AttackKey Key;
    CHECK(!Key.IsValid() && Key.GetName().empty());
    Key = { 1,
            AttackKey::kNoVariant,
            AttackKey::Place::Ground,
            AttackKey::Situation::Usual,
            AttackKey::Press::Pressed,
            AttackKey::Kind::Light,
            AttackKey::Weapon::Sword,
            0 };
    CHECK(Key.IsValid() && Key.GetName() == "sws_spd_trg_def_g_c01");
    Key.m_Kind = AttackKey::Kind::Heavy;
    Key.m_Press = AttackKey::Press::Held;
    Key.m_Place = AttackKey::Place::Air;
    Key.m_Step = 12;
    CHECK(Key.GetName() == "sws_hvy_hld_def_a_c12");
    Key.m_Situation = AttackKey::Situation::Dodge;
    Key.m_DodgeSide = 0;
    CHECK(Key.GetName() == "sws_hvy_hld_ddgb_a_c12");
    Key.m_DodgeSide = AttackKey::kDodgeForward;
    CHECK(Key.GetName() == "sws_hvy_hld_ddgf_a_c12");
}

static void TestCancels(void)
{
    using snow::ActionCancel;
    using snow::Wish;
    using By = ActionCancel::By;
    using What = ActionCancel::What;

    ActionCancel Cancel;
    CHECK(!Cancel.AllowsPressed(Wish::Light) && !Cancel.AllowsHeld(Wish::Light) && !Cancel.Allows(What::Move));
    Cancel.Set(What::Light, By::Pressed, true);
    Cancel.Set(What::Move, By::Both, true);
    CHECK(Cancel.AllowsPressed(Wish::Light) && !Cancel.AllowsHeld(Wish::Light) && !Cancel.AllowsPressed(Wish::Heavy));
    CHECK(Cancel.Allows(What::Move) && !Cancel.Allows(What::Fall));

    // What an action has changed is again as before it, however often it did; what it has set for the state stays.
    Cancel.SetForAction(What::Light, By::Pressed, false);
    Cancel.SetForAction(What::Light, By::Pressed, true);
    Cancel.SetForAction(What::Light, By::Pressed, false);
    Cancel.SetForAction(What::Magic, By::Both, true);
    Cancel.Set(What::Dodge, By::Both, true);
    CHECK(!Cancel.AllowsPressed(Wish::Light) && Cancel.AllowsPressed(Wish::FirstMagic) && Cancel.AllowsHeld(Wish::LastMagic));
    Cancel.EndAction();
    CHECK(Cancel.AllowsPressed(Wish::Light) && !Cancel.AllowsPressed(Wish::FirstMagic) && Cancel.AllowsPressed(Wish::Dodge));

    Cancel.Set(What::Everything, By::Both, true);
    CHECK(Cancel.AllowsHeld(Wish::KaineDash) && Cancel.Allows(What::Weapon) && Cancel.Allows(What::OnGround));
}

static void TestHitStop(void)
{
    snow::HitStop& Stop = snow::HitStop::GetInstance();
    Stop.Clear();
    CHECK(Stop.GetRate() == 1.0f);

    snow::HitStopSpec Spec = {};
    Spec.m_Seconds = 0.5f;
    Spec.m_Rate = 0.25f;
    Spec.m_PauseFrames = 6.0f;
    Stop.Start(Spec, nullptr);
    CHECK(Stop.GetRate() == 0.0f);
    Stop.Update(0.125f);
    CHECK(Stop.GetRate() == 0.25f);
    Stop.Update(0.375f);
    CHECK(Stop.GetRate() == 1.0f);

    // A weapon may make it longer and slower.
    snow::HitRates Rates = {};
    Rates.m_StopTime = 2.0f;
    Rates.m_StopRate = 0.5f;
    Spec.m_PauseFrames = 0.0f;
    Stop.Start(Spec, &Rates);
    CHECK(Stop.GetRate() == 0.125f);
    Stop.Update(0.75f);
    CHECK(Stop.GetRate() == 0.125f);
    Stop.Update(0.25f);
    CHECK(Stop.GetRate() == 1.0f);
}

static void TestSwingLevels(void)
{
    static constexpr snow::WeaponSwingPackage kLevels = { { 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f } };

    CHECK(kLevels.FindLevel(0.0f) == 0 && kLevels.FindLevel(0.45f) == 4 && kLevels.FindLevel(0.5f) == 5 && kLevels.FindLevel(7.0f) == 9);
}

/** @brief One blow of the player from the button to the end, with a list as the game's are. */
static void TestBlow(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    using snow::ActionCancel;
    using snow::command::DamageHit;
    using snow::command::DamageHitSpec;
    using snow::command::EndDamageHit;
    using snow::command::WaitTime;

    const auto Wait = [](int32_t Frames) { return ActionFile::Make(WaitTime::kType, Frames); };
    const auto Allow = [](ActionCancel::What What)
    { return ActionFile::Make(snow::command::SetCancel::kType, What, ActionCancel::By::Pressed, uint8_t{ 1 }, uint8_t{ 0 }); };

    // Two hits of one group are one blow: half and all of what the player is worth, one and two metres ahead.
    const auto Hit = [](float LifeRate, float Ahead)
    {
        DamageHit Command = {};
        Command.m_Type = DamageHit::kType;
        Command.m_Id = 1;
        Command.m_Group = 1;
        Command.m_Place.m_Offset[2] = Ahead;
        Command.m_Place.m_Owner = snow::command::ActionPlace::Owner::Waist;
        Command.m_Spec.m_LifeRate = LifeRate;
        Command.m_Spec.m_Kind = DamageHitSpec::Kind::Second;
        Command.m_Spec.m_Strength = 2;
        Command.m_Spec.m_Size = 0.5f;
        Command.m_Spec.m_Extent[0] = Command.m_Spec.m_Extent[1] = Command.m_Spec.m_Extent[2] = 1.0f;
        ActionFile::Command Bytes(sizeof(Command));
        memcpy(Bytes.data(), &Command, sizeof(Command));

        return Bytes;
    };

    ActionFile Lists;
    Lists.Add("sws_spd_trg_def_g_c01_begin", { Wait(3), Hit(0.5f, 1.0f), Hit(1.0f, 2.0f), Wait(6), ActionFile::Make(EndDamageHit::kType, 1),
                                               Allow(ActionCancel::What::Light), Wait(12) });
    Lists.Add("sws_spd_trg_def_g_c02_begin", { Wait(3) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.AddActions(*Actions);
    Player.PlaceAt({}, true);

    PlayerInput Input;
    const auto Go = [&Player, &Input](int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            DamageMan::GetInstance().Clear();
            Player.SetInput(Input, kSeconds);
            Player.PrepareExecute(kSeconds);
            Player.Execute(kSeconds);
            Player.UpdateModel(kSeconds);
            Player.LastUpdate(kSeconds);
        }
    };
    const auto IsDoing = [&Player](const char* Name)
    {
        const char* const pList = Player.GetCommands().GetListName();

        return pList != nullptr && strcmp(pList, Name) == 0;
    };
    const auto GetHits = [](void) { return DamageMan::GetInstance().GetHits(); };

    // A script that waits for a blow hears of it, but not of a buddy's.
    static constexpr int32_t kStrikes = 229;
    ScriptCallbacks& Calls = ScriptCallbacks::GetInstance();
    Calls.Clear();
    Calls.Add("Struck", 1, ScriptCallbacks::Kind::Message, ScriptCallbacks::Mode::Once, { static_cast<float>(kStrikes) }, {});
    const auto HasHeard = [&Calls](void)
    {
        Calls.Update({ .m_DeltaSeconds = 0.01f });

        return Calls.TakeNext(false).has_value();
    };

    Player.SetBuddy(true);
    Player.TellScripts(kStrikes);
    CHECK(!HasHeard());
    Player.SetBuddy(false);

    Go(2);
    CHECK(!HasHeard());
    Input.m_FightHeld = 1u << static_cast<uint32_t>(FightButton::Light);
    Go(1);
    CHECK(IsDoing("sws_spd_trg_def_g_c01_begin") && Player.GetCurrentWish() == snow::Wish::Light && GetHits().empty());
    CHECK(HasHeard());
    Calls.Clear();

    // Nothing gets in before the action says so, and the button that stays down is not pressed again.
    Go(4);
    CHECK(GetHits().size() == 2);

    if (GetHits().size() == 2)
    {
        const DamageInfo& First = GetHits()[0];
        const DamageInfo& Second = GetHits()[1];
        CHECK(First.m_Blow != 0 && First.m_Blow == Second.m_Blow && First.m_Kind == 2 && First.Has(DamageFlag_Heavy));
        CHECK(First.m_Life == Numbers.GetAttack() / 2 && Second.m_Life == Numbers.GetAttack());
        CHECK(std::fabs(Second.m_Point.m_Z - First.m_Point.m_Z - 1.0f) < 1e-5f && First.m_Point.m_Y > 0.5f);
        CHECK(First.m_Attacker == Player.GetHandle() && (First.m_Teams & CActor::Kind_Enemy) != 0);
    }

    Go(4);
    CHECK(GetHits().empty() && IsDoing("sws_spd_trg_def_g_c01_begin"));

    // The next press leads on in the combo, and the end of it back to moving.
    Input.m_FightHeld = 0;
    Go(1);
    Input.m_FightHeld = 1u << static_cast<uint32_t>(FightButton::Light);
    Go(1);
    CHECK(IsDoing("sws_spd_trg_def_g_c02_begin") && Player.GetController().m_LastAttack.m_Step == 2);
    Go(6);
    CHECK(Player.GetCurrentWish() == snow::Wish::None && !Player.GetController().m_LastAttack.IsValid());
    DamageMan::GetInstance().Clear();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The player's guard from the button on: just in time, held, from behind, broken, and forbidden; with lists as the game's are. */
static void TestGuard(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kLong = 1000;

    using snow::ActionCancel;
    using snow::command::ModeActions;
    using snow::command::RaiseFlag;
    using snow::command::WaitForever;
    using snow::command::WaitTime;

    const auto Wait = [](int32_t Frames) { return ActionFile::Make(WaitTime::kType, Frames); };
    const auto Allow = [](ActionCancel::What What, ActionCancel::By By)
    { return ActionFile::Make(snow::command::SetCancel::kType, What, By, uint8_t{ 1 }, uint8_t{ 0 }); };
    const ActionFile::Command AllowGuard = Allow(ActionCancel::What::Guard, ActionCancel::By::Both);
    const ActionFile::Command GuardUp = Raise(RaiseFlag::Flag_GuardUp);
    const ActionFile::Command ReleasedEnds = Raise(static_cast<RaiseFlag::Flag>(RaiseFlag::Flag_ReleasedExec + 12));

    // The text lies behind the command, and the pointer counts from itself.
    static constexpr char kPrefix[] = "guard";
    static constexpr int32_t kToText = sizeof(ModeActions) - offsetof(ModeActions, m_Prefix);
    ActionFile::Command StandAsGuard = ActionFile::Make(ModeActions::kType, kToText, 0.0f, uint32_t{ 0 });
    StandAsGuard.insert(StandAsGuard.end(), std::begin(kPrefix), std::end(kPrefix));

    ActionFile Lists;
    Lists.Add("stay_guard_begin", { GuardUp, Raise(RaiseFlag::Flag_GuardsInTime), Wait(4), Raise(RaiseFlag::Flag_GuardsTooLate), Wait(2) });
    const ActionFile::Command KeepsLooking =
        ActionFile::Make(snow::command::BodyRotateType::kType, snow::BodyTurn::Stays, uint8_t{ 0 }, uint8_t{ 0 }, uint8_t{ 0 });
    Lists.Add("guard_exec_01", { GuardUp, StandAsGuard, KeepsLooking, ActionFile::Make(WaitForever::kType) });
    Lists.Add("guard_walk_f_begin", { ReleasedEnds, Wait(1) }); // over long before the state is
    Lists.Add("guard_walk_f", { ReleasedEnds, Wait(kLong) });
    Lists.Add("guard_stay", { ReleasedEnds, Wait(kLong) }); // the mode's, while the state goes on
    Lists.Add("stay_guard_end_01", { Raise(RaiseFlag::Flag_GuardDown), Wait(3) });
    Lists.Add("just_guard_begin", { Wait(3) });
    Lists.Add("guard_hit_s_f", { Wait(2), Raise(RaiseFlag::Flag_GuardGoesOn), AllowGuard, Wait(3) });
    Lists.Add("guard_break_f", { Wait(3) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;
    Runner.m_Walk.m_StickLength = 0.1f; // or it runs without the stick
    Runner.m_Run.m_StickLength = Runner.m_Dash.m_StickLength = 0.5f;

    snow::DamageSpec Spec = {};
    Spec.m_GuardAngle = 2.0f;
    Spec.m_InTimeAngle = 2.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.SetDamageSpec(Spec);
    Player.AddActions(*Actions);
    Player.PlaceAt({}, true);

    Fighter Enemy;
    uint32_t Blow = 0;
    PlayerInput Input;

    const auto Go = [&Player, &Input](int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Player.SetInput(Input, kSeconds);
            Player.PrepareExecute(kSeconds);
            Player.Execute(kSeconds);
            Player.UpdateModel(kSeconds);
            Player.LastUpdate(kSeconds);
        }
    };
    const auto Hold = [&Input](bool Value) { Input.m_FightHeld = Value ? 1u << static_cast<uint32_t>(FightButton::Slot3) : 0; };
    const auto IsDoing = [&Player](const char* Name)
    {
        const char* const pList = Player.GetCommands().GetListName();

        return pList != nullptr && strcmp(pList, Name) == 0;
    };
    const auto Strike = [&Enemy, &Player, &Blow](float Ahead, int32_t Guard)
    {
        Enemy.SetPosition({ 0.0f, 0.0f, Ahead });
        DamageInfo Hit = MakeBlow(Enemy, ++Blow, CActor::Kind_Player);
        Hit.m_Point = Player.GetWaist();
        Hit.m_Guard = Guard;
        Hit.m_Flags |= DamageFlag_Unknown200;
        CActor* const Others[] = { &Player };
        DamageMan::ExecuteHit(Hit, Others);
    };

    Go(2);

    // In the first moment nothing is lost, and the attacker is told.
    Hold(true);
    Go(2);
    CHECK(IsDoing("stay_guard_begin") && Player.GetCurrentWish() == snow::Wish::Guard);
    Strike(1.0f, 20);
    CHECK(IsDoing("just_guard_begin") && Save->m_Life[0] == 100 && Numbers.GetGuard() == 100);
    CHECK(Enemy.m_GuardedInTime == 1 && (Enemy.m_LastFlags & DamageResult_InTime) != 0);
    // The button is still down, and what it begins now is never at the right moment.
    Go(6);
    CHECK(IsDoing("stay_guard_begin") && Player.GetController().m_bGuardWasHeld);

    // Later the guard loses what the blow takes, and goes on from the middle as long as the button is held.
    Hold(false);
    Go(1);
    Hold(true);
    Go(10);
    CHECK(IsDoing("guard_stay") && Player.GetCurrentWish() == snow::Wish::Guard);
    Strike(1.0f, 20);
    CHECK(IsDoing("guard_hit_s_f") && Save->m_Life[0] == 100 && Numbers.GetGuard() == 80 && Enemy.m_GuardedInTime == 1);
    Go(5);
    CHECK(IsDoing("guard_stay") && Player.GetController().m_bGuardWasHeld);

    // Walking to the side it goes on, and the body looks where it looked.
    Input.m_Move = { 0.3f, 0.0f };
    Go(10);
    CHECK(IsDoing("guard_walk_f") && Player.GetCurrentWish() == snow::Wish::Guard && std::fabs(Player.GetYaw()) < 1.0e-4f);
    Input.m_Move = {};
    Go(5);

    // From behind it does not help.
    Strike(-1.0f, 20);
    CHECK(Save->m_Life[0] == 70 && Numbers.GetGuard() == 80);
    Go(8);

    // It breaks, and life is safe once more.
    Hold(false);
    Go(1);
    Hold(true);
    Go(10);
    Strike(1.0f, 80);
    CHECK(IsDoing("guard_break_f") && Save->m_Life[0] == 70);
    Go(8);

    // The button is let go, and a script forbids it.
    Hold(false);
    Go(1);
    Hold(true);
    Go(10);
    Hold(false);
    Go(2);
    CHECK(IsDoing("stay_guard_end_01"));
    Go(8);
    CHECK(Player.GetCurrentWish() == snow::Wish::None);
    Player.SetForbiddenByScript(snow::Forbidden_Guard, true);
    Hold(true);
    Go(3);
    CHECK(Player.GetCurrentWish() == snow::Wish::None);

    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The large shade without a model, whose motions are over at once: it is hurt, dies, does not count any more, fades and is gone. */
static void TestLargeShade(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kGroup = 7;
    static constexpr int32_t kLife = 1000;
    static constexpr int32_t kFramesAtLeast = 225; // 0.8 s and then 3 s are 228
    static constexpr int32_t kFramesAtMost = 260;

    using HitFlag = CActorVehicle::HitFlag;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    ActorMan& Actors = ActorMan::GetInstance();
    ScriptActors& Scripts = ScriptActors::GetInstance();
    auto* const pShade = static_cast<CActorVehicle*>(Actors.Create(ActorMan::ClassNumber::MachomanLeader, {}));
    const CActor::Handle Which = pShade->GetHandle();
    SetNumbers(pShade->GetNumbers(), kLife, 0, 500);
    pShade->SetParameters(&pShade->GetNumbers());
    pShade->Begin();
    Scripts.Add(*pShade, kGroup);
    CHECK(pShade->GetLifeToFlinch() == 7 && pShade->GetLifeToFall() == 50 && Scripts.Count(kGroup) == 1);

    Fighter Attacker;
    Attacker.SetKind(CActor::Kind_Player);
    Attacker.SetPosition({ 0.0f, 0.0f, 1.5f });

    const auto Strike = [&](uint32_t Blow, int32_t Life, uint32_t Flags)
    {
        DamageInfo Hit = MakePlainHit(Life, 0, 5);
        Hit.m_Attacker = Attacker.GetHandle();
        Hit.m_Blow = Blow;
        Hit.m_Teams = CActor::Kind_Enemy;
        Hit.m_Point = pShade->GetWaist();
        Hit.m_Flags |= Flags;
        CActor* const Others[] = { pShade };
        DamageMan::ExecuteHit(Hit, Others);
    };
    const auto Go = [&Actors](void)
    {
        Actors.DeleteRemoved();
        Actors.PrepareExecute(kSeconds);
        Actors.Execute(kSeconds);
        Actors.Update(kSeconds);
    };

    // The flags are for one frame.
    Strike(1, 100, DamageFlag_Heavy);
    CHECK(pShade->GetNumbers().GetLife() == kLife - 100 && pShade->HasHitFlag(HitFlag::Heavy) && !pShade->HasHitFlag(HitFlag::Middle));
    Go();
    CHECK(!pShade->HasHitFlag(HitFlag::Heavy) && pShade->GetHitBallCount() == 1);

    // The last blow: it stands there for a while, but nobody counts it and nothing hits it.
    Strike(2, kLife, 0);
    CHECK(!pShade->IsAlive() && Scripts.Count(kGroup) == 0 && pShade->GetHitBallCount() == 0 && Attacker.m_Kills == 1);

    int32_t Frames = 0;

    while (CActor::Find(Which) != nullptr && !CActor::Find(Which)->IsDead() && Frames < 2 * kFramesAtMost)
    {
        Go();
        ++Frames;
    }

    CHECK(Frames >= kFramesAtLeast && Frames <= kFramesAtMost);

    Actors.DeleteAll();
    Scripts.Clear();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief In which quarter somebody is, by retail's numbers. The left is +x for who looks along z. */
static void TestQuarters(void)
{
    using Quarter = BattleSense::Quarter;

    Fighter Who;
    CHECK(BattleSense::GetQuarter(Who, { 1.0f, 9.0f, 1.1f }) == Quarter::Ahead);
    CHECK(BattleSense::GetQuarter(Who, { 1.0f, 0.0f, -1.1f }) == Quarter::Behind);
    CHECK(BattleSense::GetQuarter(Who, { 1.2f, 0.0f, 1.1f }) == Quarter::Left);
    CHECK(BattleSense::GetQuarter(Who, { -1.2f, 0.0f, -1.1f }) == Quarter::Right);
    CHECK(BattleSense::IsToLeft(Who, { 0.1f, 0.0f, -5.0f }) && !BattleSense::IsToLeft(Who, { -0.1f, 0.0f, 5.0f }));
    CHECK(BattleSense::IsBehind(Who, { 5.0f, 0.0f, -0.1f }) && !BattleSense::IsBehind(Who, { 5.0f, 0.0f, 0.1f }));

    // The same after half a turn, and somewhere else.
    CMatrix Turned = tp::K_MATH::MakeRotationY(std::numbers::pi_v<float>);
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, { 10.0f, 0.0f, 10.0f });
    Who.SetMatrix(Turned);
    CHECK(BattleSense::GetQuarter(Who, { 11.0f, 0.0f, 8.0f }) == Quarter::Ahead);
    CHECK(BattleSense::GetQuarter(Who, { 8.0f, 0.0f, 9.0f }) == Quarter::Left);
}

/** @brief The class 21 is the small shade with a sword once more, under another number and with other models: 0x140146350 makes both. */
static void TestOtherSmallShades(void)
{
    static constexpr std::string_view kModels[] = { "LMM010", "LMM011", "LMM012", "LMM013" };
    static constexpr int32_t kDraws = 2000;

    ActorMan& Actors = ActorMan::GetInstance();
    const ActorKind* const pSword = FindActorKind("SMS010");

    for (const std::string_view Model : kModels)
    {
        const ActorKind* const pKind = FindActorKind(Model);
        CHECK(pKind != nullptr && static_cast<int32_t>(pKind->m_Class) == 21);
        CHECK(pKind->m_Speeds.m_Run == pSword->m_Speeds.m_Run && pKind->m_Speeds.m_Turn < pSword->m_Speeds.m_Turn);
    }

    auto* const pShade = dynamic_cast<CActorSmallmanSword*>(Actors.Create(ActorMan::ClassNumber::SmallmanSwordOther, {}));
    CHECK(pShade != nullptr && pShade->GetClassNumber() == 21);

    // Those of the first map in which they are stand and look, and never strike: the map's own table has 0 for their wish to, and then
    // there is no dice (0x1402A41F0). That is not a fault. The same models in the next map have none, and take the 20 of the common table.
    int32_t Wishes[2] = {};

    for (int32_t Draw = 0; Draw < kDraws; ++Draw)
    {
        pShade->SetHabits({ .m_Eagerness = 0.0f, .m_AttackWish = 0.0f }, 0);
        Wishes[0] += pShade->WantsToAttack() ? 1 : 0;
        pShade->SetHabits({ .m_Eagerness = 60.0f, .m_AttackWish = 20.0f }, 0);
        Wishes[1] += pShade->WantsToAttack() ? 1 : 0;
    }

    CHECK(Wishes[0] == 0);
    CHECK(Wishes[1] > kDraws * 7 / 10 && Wishes[1] < kDraws * 9 / 10);

    // In a rage it wants to a quarter more often: here always.
    pShade->Enrage(1.0f);
    CHECK(pShade->IsEnraged() && pShade->WantsToAttack());

    Actors.DeleteAll();
}

/** @brief Whoever steps aside from a blow does not step off the floor. The left is +x for who looks along z. */
static void TestFreeSides(void)
{
    using Quarter = BattleSense::Quarter;
    using Obstacle = BattleSense::Obstacle;

    static constexpr float kStep = 4.5f;
    static constexpr Quarter kLeftFirst[] = { Quarter::Left, Quarter::Right };

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare()); // 10 metres to each side
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    ActorMan& Actors = ActorMan::GetInstance();
    auto* const pShade = static_cast<CActorVehicle*>(Actors.Create(ActorMan::ClassNumber::SmallmanSword, {}));

    CHECK(BattleSense::FindFreeSide(*pShade, kLeftFirst, kStep) == Quarter::Left);
    CHECK(BattleSense::FindStepBack(*pShade, kStep) == Quarter::Behind);

    pShade->SetPosition({ 8.0f, 0.0f, 0.0f });
    CHECK(BattleSense::FindObstacle(*pShade, CVector{ 1.0f, 0.0f, 0.0f }, kStep) == Obstacle::NoFloor);
    CHECK(BattleSense::FindFreeSide(*pShade, kLeftFirst, kStep) == Quarter::Right);

    pShade->SetPosition({ 8.0f, 0.0f, -8.0f });
    CHECK(BattleSense::FindStepBack(*pShade, kStep) == Quarter::Right);

    // On a floor as small as that there is no way at all.
    pShade->SetPosition({ 0.0f, 0.0f, 0.0f });
    CHECK(BattleSense::FindStepBack(*pShade, 3.0f * kStep) == Quarter::Nowhere);

    Actors.DeleteAll();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief What happens now and then happens as often at any frame rate. */
static void TestChancesAtAnyFrameRate(void)
{
    static constexpr float kEvery = 0.5f;
    static constexpr int32_t kSeconds = 2000;

    for (const int32_t Rate : { 30, 60, 144, 240 })
    {
        int32_t Count = 0;

        for (int32_t Frame = 0; Frame < kSeconds * Rate; ++Frame)
        {
            Count += BattleSense::HappensWithin(kEvery, 1.0f / static_cast<float>(Rate)) ? 1 : 0;
        }

        CHECK(std::abs(Count - static_cast<int32_t>(kSeconds / kEvery)) < kSeconds / 10);
    }
}

/** @brief Somebody whom no ball fits: a ball of a hit touches what of the collision is theirs, and nothing else does. */
class Colossus final : public CActorBodyBase
{
public:
    Colossus(void)
    {
        SetKind(Kind_Enemy);
        SetParameters(&m_Numbers);
        SetNumbers(m_Numbers, 100, 50, 30);
        m_bHasHitBall = false;
    }

    int32_t GetBodyNumber(void) const noexcept override { return 0x100; }

    CParamSetForVehicle m_Numbers;
};

static void TestHitOnBody(void)
{
    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Skin = World.Load(MakeSquare());
    Colossus Target;
    Fighter Other;
    PlacedCollision Placed;
    World.PlaceMovable(Skin, CollisionGroup::Moving, { Target.GetHandle().m_Index, Target.GetHandle().m_Serial }, Placed);

    DamageInfo Hit;
    Hit.m_Size = 0.5f;
    Hit.m_Point = { 0.1f, 0.4f, 0.1f };
    CHECK(DamageMan::FindTouchedBody(Target, Hit).m_bHit);
    CHECK(!DamageMan::FindTouchedBody(Other, Hit).m_bHit);

    Hit.m_Point.m_Y = 0.6f;
    CHECK(!DamageMan::FindTouchedBody(Target, Hit).m_bHit);

    Hit.m_Point.m_Y = 0.4f;
    Hit.m_Extent = { 1.0f, 1.0f, 2.0f };
    CHECK(!DamageMan::FindTouchedBody(Target, Hit).m_bHit);

    // The result says where, and that it is no ball.
    Fighter Attacker;
    Attacker.SetKind(CActor::Kind_Player);
    DamageInfo Blow = MakeBlow(Attacker, 1, CActor::Kind_Enemy);
    Blow.m_Point = { 0.1f, 0.4f, 0.1f };
    Blow.m_Size = 0.5f;
    CActor* const Others[] = { &Target };
    DamageMan::ExecuteHit(Blow, Others);
    CHECK(Target.m_Numbers.GetLife() == 70 && Attacker.m_OwnHits == 1);

    World.Remove(Placed);
    World.Unload(Skin);
}

/** @brief The blows of the small shade with bare hands, against what retail's 0x140234FD0 answers in an emulator (measured). */
static void TestGrappleBlows(void)
{
    struct Expected
    {
        int32_t m_Motion;
        float m_From;
        float m_To;
        uint32_t m_Flags;
        int32_t m_Part;
        float m_Radius;
        float m_LeastBonus;
        float m_MostBonus;
    };

    static constexpr float kStep = 0.125f; // of a frame, as the emulator went
    static constexpr float kLongest = 120.0f;
    static constexpr Expected kAll[] = {
        { 9, -1.0f, -1.0f, 0, 0, 0.0f, 0.0f, 0.0f },          { 10, 40.0f, 49.0f, 0x200, 0, 0.5f, 0.0f, 0.0f },
        { 11, 38.0f, 48.0f, 0x200, 2, 0.5f, 0.0f, 0.0f },     { 12, 45.0f, 50.0f, 0x204, 4, 0.5f, 0.3f, 0.75f },
        { 13, 41.0f, 46.0f, 0x204, 5, 0.7f, 0.3f, 0.75f },    { 14, 35.0f, 42.0f, 0x204, 4, 0.5f, 0.5f, 0.85f },
        { 15, 42.0f, 49.0f, 0x204, 4, 0.5f, 0.7f, 0.9f },     { 16, -1.0f, -1.0f, 0, 0, 0.0f, 0.0f, 0.0f },
    };

    CActorSmallmanGrapple Shade;
    SetNumbers(Shade.GetNumbers(), 100, 0, 0);
    Shade.SetParameters(&Shade.GetNumbers());

    for (const Expected& Next : kAll)
    {
        int32_t WrongFrames = 0;

        for (float Frame = 0.0f; Frame < kLongest; Frame += kStep)
        {
            CAttacker::Hits Hits;
            const EnemyHit& Hit = Hits[0];
            const bool Strikes = Shade.GetAttackHits(Hits, static_cast<CActorVehicle::MotionNumber>(Next.m_Motion), Frame);
            const bool IsRight = !Strikes || (Hit.m_Flags == Next.m_Flags && Hit.m_FirstPart == Next.m_Part && Hit.m_LastPart == Next.m_Part &&
                                              Hit.m_Radius == Next.m_Radius && Hit.m_Bonus >= Next.m_LeastBonus &&
                                              Hit.m_Bonus <= Next.m_MostBonus && Hits[1].m_Flags == 0);

            if (Strikes != (Frame >= Next.m_From && Frame <= Next.m_To) || !IsRight)
            {
                ++WrongFrames;
            }
        }

        CHECK(WrongFrames == 0);
    }
}

/** @brief The blows of the giant with one eye, against what retail's 0x1401BA950 answers in an emulator (measured). */
static void TestGiantsBlows(void)
{
    static constexpr uint32_t kSwing = 0x228;
    static constexpr uint32_t kSlam = 0x102;
    static constexpr int32_t kNone = 0; // so many hits

    struct Expected
    {
        int32_t m_Motion;
        float m_Frame;
        int32_t m_Count;
        uint32_t m_Flags;
        int32_t m_Part;
        float m_Radius;
        CVector m_First;
        CVector m_Last;
    };

    static constexpr Expected kAll[] = {
        { 6, 81.9f, kNone, 0, 0, 0.0f, {}, {} },
        { 6, 82.0f, 1, kSwing, 0, 1.2f, { 0.3f, 0.0f, 0.0f }, { 0.3f, 0.0f, 0.0f } },
        { 6, 88.0f, 2, kSwing, 0, 1.2f, { 0.3f, 0.0f, 0.0f }, { 1.6f, -0.3f, 0.0f } },
        { 6, 98.0f, 2, kSwing, 0, 1.2f, { 0.3f, 0.0f, 0.0f }, { 1.6f, -0.3f, 0.0f } },
        { 6, 98.2f, 1, kSwing, 0, 1.2f, { 0.3f, 0.0f, 0.0f }, { 0.3f, 0.0f, 0.0f } },
        { 6, 100.1f, kNone, 0, 0, 0.0f, {}, {} },
        { 7, 102.9f, kNone, 0, 0, 0.0f, {}, {} },
        { 7, 103.0f, 2, kSlam, 2, 1.2f, { -0.5f, 0.2f, -0.8f }, { -1.6f, -1.4f, -0.8f } },
        { 7, 110.1f, kNone, 0, 0, 0.0f, {}, {} },
        { 8, 65.0f, 1, kSwing, 0, 1.2f, { 0.2f, 0.0f, 0.0f }, { 0.2f, 0.0f, 0.0f } },
        { 8, 70.0f, 3, kSwing, 0, 1.2f, { 0.2f, 0.0f, 0.0f }, { 2.2f, -0.8f, 0.0f } },
        { 8, 89.1f, 1, kSwing, 0, 1.2f, { 0.2f, 0.0f, 0.0f }, { 0.2f, 0.0f, 0.0f } },
        { 8, 90.1f, kNone, 0, 0, 0.0f, {}, {} },
        { 9, 162.0f, 1, kSlam, 5, 1.0f, { 0.0f, 0.2f, 0.1f }, { 0.0f, 0.2f, 0.1f } },
        { 9, 172.1f, kNone, 0, 0, 0.0f, {}, {} },
        { 10, 90.0f, 2, kSwing, 2, 1.2f, { -0.3f, 0.2f, 0.0f }, { -1.6f, -0.3f, 0.0f } },
        { 11, 80.0f, 3, kSwing, 2, 1.2f, { -0.2f, 0.0f, 0.0f }, { -2.2f, -0.8f, 0.0f } },
        { 1, 100.0f, 1, 0x88, -1, 4.0f, {}, {} },
        { 0, 50.0f, kNone, 0, 0, 0.0f, {}, {} },
        { 32, 90.0f, kNone, 0, 0, 0.0f, {}, {} },
    };

    const auto IsNear = [](const CVector& Left, const CVector& Right) { return tp::K_MATH::GetLength(Left - Right) < 0.0001f; };

    CActorGiantCycrops Giant;
    SetNumbers(Giant.GetNumbers(), 100, 0, 0);
    Giant.SetParameters(&Giant.GetNumbers());

    for (const Expected& Next : kAll)
    {
        CAttacker::Hits Hits;
        const bool Strikes = Giant.GetAttackHits(Hits, static_cast<CActorVehicle::MotionNumber>(Next.m_Motion), Next.m_Frame);
        const auto Count = static_cast<int32_t>(std::ranges::count_if(Hits, [](const EnemyHit& Hit) { return Hit.m_Flags != 0; }));
        const bool IsRight = Strikes ? Next.m_Count > 0 && Count == Next.m_Count && Hits[0].m_Flags == Next.m_Flags &&
                                           Hits[0].m_FirstPart == Next.m_Part && Hits[0].m_Radius == Next.m_Radius &&
                                           IsNear(Hits[0].m_Offset, Next.m_First) &&
                                           IsNear(Hits[static_cast<size_t>(Count - 1)].m_Offset, Next.m_Last)
                                     : Next.m_Count == kNone;

        if (!IsRight)
        {
            printf("motion %d, frame %g\n", Next.m_Motion, Next.m_Frame);
        }

        CHECK(IsRight);
    }

    // The hand pushes along its way: the right one to the left at first, and then further round; the left one the other way.
    static constexpr int32_t kDraws = 200;

    for (int32_t Draw = 0; Draw < kDraws; ++Draw)
    {
        const auto GetPush = [&Giant](int32_t Motion, float Frame)
        {
            CAttacker::Hits Hits;
            Giant.GetAttackHits(Hits, static_cast<CActorVehicle::MotionNumber>(Motion), Frame);

            return std::atan2(Hits[0].m_Direction.m_X, Hits[0].m_Direction.m_Z) / std::numbers::pi_v<float>;
        };
        const auto IsIn = [](float Value, float From, float To) { return Value >= From - 0.001f && Value <= To + 0.001f; };

        CHECK(IsIn(GetPush(6, 84.0f), -0.1f, 0.1f) && IsIn(GetPush(6, 86.0f), 0.15f, 0.35f) && IsIn(GetPush(6, 94.0f), 0.4f, 0.6f));
        CHECK(IsIn(GetPush(6, 96.0f), 0.5f, 0.7f) && IsIn(GetPush(10, 96.0f), -0.7f, -0.5f));
        CHECK(IsIn(GetPush(8, 85.0f), -0.85f, -0.65f) && IsIn(GetPush(11, 72.0f), 0.15f, 0.35f) && GetPush(11, 89.5f) == 0.0f);
    }

    CHECK(Giant.GetBodyNumber() == 0x100 && !Giant.IsShieldedByWalls());
}

/** @brief Whatever strikes the giant, it keeps 1 of its life as long as it is one that ends by a mark. */
static void TestGiantKeepsLife(void)
{
    ActorMan& Actors = ActorMan::GetInstance();
    auto* const pGiant = static_cast<CActorVehicle*>(Actors.Create(ActorMan::ClassNumber::GiantCycrops, {}));
    SetNumbers(pGiant->GetNumbers(), 100, 0, 0);
    pGiant->SetParameters(&pGiant->GetNumbers());
    pGiant->SetHabits({ .m_SightDistance = 50.0f, .m_SightAngle = 180.0f, .m_Eagerness = 100.0f, .m_BlowsToFall = 30 }, 0);
    pGiant->Begin();

    const auto Strike = [pGiant](uint32_t Blow)
    {
        DamageInfo Hit = MakePlainHit(500, 0, 5);
        Hit.m_Blow = Blow;
        DamageResult Result;
        Result.m_pHit = &Hit;

        return pGiant->MeetHit(Hit, Result, pGiant->GetBodyNumber());
    };

    CHECK(Strike(1) && pGiant->IsAlive() && pGiant->GetNumbers().GetLife() == 1);

    // One that does not, dies.
    pGiant->SetHabits({ .m_Eagerness = 100.0f }, 0);
    pGiant->Begin();
    CHECK(Strike(2) && !pGiant->IsAlive());

    Actors.DeleteAll();
}

/** @brief How the giant ends: with its last life comes a mark. Broken in time it dies, else it gets up; at 60 and 240 frames a second. */
static void TestGiantsMark(void)
{
    static constexpr int32_t kLife = 1000;
    static constexpr int32_t kMarkLife = 200; // a fifth of it, and so much it has when it gets up again
    static constexpr float kMarkSeconds = 8.0f;
    static constexpr float kNear = 0.05f;

    /** @brief Nobody's, as there is no player here: its hits count for the player's. */
    class Striker final : public CActorBodyBase
    {
    public:
        const CActor* GetMaster(void) const noexcept override { return snow::PlayableManager::GetInstance().GetPlayer(); }
    };

    const Striker Player;
    ActorMan& Actors = ActorMan::GetInstance();
    ActionMarkers& Marks = ActionMarkers::GetInstance();

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        for (const bool IsInTime : { true, false })
        {
            const float Seconds = 1.0f / FrameRate;
            auto* const pGiant = static_cast<CActorGiantCycrops*>(Actors.Create(ActorMan::ClassNumber::GiantCycrops, {}));
            SetNumbers(pGiant->GetNumbers(), kLife, 0, 0);
            pGiant->SetParameters(&pGiant->GetNumbers());
            pGiant->SetHabits({ .m_SightDistance = 50.0f, .m_SightAngle = 180.0f, .m_Eagerness = 100.0f, .m_BlowsToFall = 30 }, 0);
            pGiant->Begin();

            const auto Go = [&](float Time)
            {
                for (int32_t Frame = 0; Frame < static_cast<int32_t>(std::ceil(Time * FrameRate)); ++Frame)
                {
                    StateMessages::GetInstance().Update(Seconds);
                    pGiant->ExecuteFourth(Seconds);
                    pGiant->UpdateModel(Seconds);
                    Marks.Update(Seconds);
                }
            };
            const auto Strike = [&Player](CActor& Whom, int32_t Life, uint32_t Blow, int32_t Ball)
            {
                DamageInfo Hit = MakePlainHit(Life, 0, 5);
                Hit.m_Blow = Blow;
                Hit.m_Attacker = Player.GetHandle();
                DamageResult Result;
                Result.m_pHit = &Hit;

                return Whom.MeetHit(Hit, Result, Ball);
            };

            Go(0.1f);
            CHECK(Marks.GetMarkers().empty() && Strike(*pGiant, 5 * kLife, 1, pGiant->GetBodyNumber()));
            Go(0.1f);
            CHECK(pGiant->IsAlive() && pGiant->GetNumbers().GetLife() == 1 && Marks.IsOn(*pGiant));

            CActor* const pMark = CActor::Find(Marks.GetDummy());
            CHECK(pMark != nullptr && Marks.GetMarkers().size() == 1);

            if (pMark == nullptr || Marks.GetMarkers().empty())
            {
                return;
            }

            CHECK(Marks.GetMarkers()[0].m_Life == kMarkLife);

            // Whatever strikes the giant itself is no help now.
            Strike(*pGiant, kLife, 2, pGiant->GetBodyNumber());
            Go(0.1f);
            CHECK(pGiant->IsAlive() && Marks.IsOn(*pGiant));

            CHECK(pMark->GetHitBallCount() == 1 && Strike(*pMark, kMarkLife / 2, 3, 0));
            CHECK(Marks.GetMarkers()[0].m_Life == kMarkLife / 2);

            if (IsInTime)
            {
                CHECK(Strike(*pMark, kMarkLife / 2, 4, 0) && !Marks.IsOn(*pGiant));
                Go(0.1f);
                CHECK(!pGiant->IsAlive());
            }
            else
            {
                Go(kMarkSeconds * (1.0f - Marks.GetTimeShare()) - kNear);
                CHECK(Marks.IsOn(*pGiant) && pGiant->GetNumbers().GetLife() == 1);
                Go(2.0f * kNear);
                CHECK(!Marks.IsOn(*pGiant) && pGiant->IsAlive() && pGiant->GetNumbers().GetLife() == kMarkLife);

                // What the mark has lost already counts for the next one.
                Go(0.1f);
                CHECK(Strike(*pGiant, kLife, 5, pGiant->GetBodyNumber()));
                Go(0.1f);
                CHECK(Marks.GetMarkers().size() == 1 && Marks.GetMarkers()[0].m_Life == kMarkLife / 2);
            }

            Marks.Clear();
            Actors.DeleteAll();
            StateMessages::GetInstance().Update(1.0f);
        }
    }

    // Each letter of the ring stands for a twelfth of the life, and the last one goes with the mark itself.
    CHECK(ActionMarkerRings::CountBroken(1200, 1200) == 0 && ActionMarkerRings::CountBroken(1100, 1200) == 0);
    CHECK(ActionMarkerRings::CountBroken(1099, 1200) == 1 && ActionMarkerRings::CountBroken(600, 1200) == 5);
    CHECK(ActionMarkerRings::CountBroken(1, 1200) == 11 && ActionMarkerRings::CountBroken(0, 0) == 0);
}

/** @brief The blows of the two with the spears, against what retail's 0x1401D9950 answers in an emulator, for both and in a rage (measured). */
static void TestBlowsOfTwo(void)
{
    struct Expected
    {
        int32_t m_Motion;
        float m_From;
        float m_To;
        uint32_t m_Flags;
        uint32_t m_FlagsInRage;
        int32_t m_Count; // of hits
        int32_t m_FirstPart;
        int32_t m_LastPart;
        int32_t m_BallCount;
        float m_Radius;
        int32_t m_Life; // for an attack of 1000
    };

    static constexpr float kStep = 0.125f; // of a frame, as the emulator went
    static constexpr float kLongest = 260.0f;
    static constexpr int32_t kAttack = 1000;
    static constexpr int32_t kNone = -1; // no part
    static constexpr Expected kAll[] = {
        { 9, -1.0f, -1.0f, 0, 0, 0, 0, 0, 0, 0.0f, 0 },
        { 10, 120.0f, 130.0f, 0x204, 0x20C, 1, 0, 57, 3, 0.0f, 1000 },
        { 11, 70.0f, 79.875f, 0x204, 0x20C, 1, 300, 57, 5, 0.0f, 1000 },
        { 11, 80.0f, 93.0f, 0x204, 0x20C, 1, 52, 57, 5, 0.0f, 1000 },
        { 11, 93.125f, 104.0f, 0x204, 0x20C, 1, 300, 57, 5, 0.0f, 1000 },
        { 12, 80.0f, 110.0f, 0x204, 0x20C, 4, 300, 300, 1, 0.9f, 1000 },
        { 13, 123.0f, 128.5f, 0x206, 0x206, 1, 2, 3, 3, 0.0f, 1000 },
        { 13, 167.0f, 174.0f, 0x208, 0x208, 1, 0, 57, 3, 0.0f, 1000 },
        { 14, 60.0f, 100.0f, 0x80, 0x80, 1, kNone, kNone, 5, 1.5f, 1200 },
        { 14, 100.125f, 140.0f, 0x100, 0x100, 1, kNone, kNone, 5, 3.0f, 1200 },
        { 15, 190.0f, 248.0f, 0x100, 0x100, 1, 0, 57, 5, 0.0f, 1500 },
        { 65, 0.0f, kLongest, 0x102, 0x102, 1, kNone, kNone, 5, 3.0f, 1000 },
        { 74, -1.0f, -1.0f, 0, 0, 0, 0, 0, 0, 0.0f, 0 },
    };

    ActorMan& Actors = ActorMan::GetInstance();

    for (const ActorMan::ClassNumber Class : { ActorMan::ClassNumber::Hansel, ActorMan::ClassNumber::HanselOther })
    {
        auto* const pBoss = static_cast<CActorHansel*>(Actors.Create(Class, {}));
        const float Side = Class == ActorMan::ClassNumber::Hansel ? 1.0f : -1.0f;
        EnemyParam Source = {};
        Source.m_Level = 1;
        Source.m_Life = kAttack;
        Source.m_Attack = kAttack;
        pBoss->GetNumbers().Set(Source, true);
        pBoss->SetParameters(&pBoss->GetNumbers());

        for (const bool Rages : { false, true })
        {
            pBoss->SetMood(Rages ? CActorHansel::Mood::Rages : CActorHansel::Mood::Calm);
            int32_t WrongFrames = 0;

            for (const Expected& Next : kAll)
            {
                for (float Frame = 0.0f; Frame < kLongest; Frame += kStep)
                {
                    CAttacker::Hits Hits;
                    const EnemyHit& Hit = Hits[0];
                    const bool Strikes = pBoss->GetAttackHits(Hits, static_cast<CActorVehicle::MotionNumber>(Next.m_Motion), Frame);
                    const auto IsOfSame = [&Next, Frame](const Expected& Other)
                    { return Other.m_Motion == Next.m_Motion && Frame >= Other.m_From && Frame <= Other.m_To; };
                    const bool IsIn = Frame >= Next.m_From && Frame <= Next.m_To;

                    if (!IsIn)
                    {
                        WrongFrames += Strikes != std::ranges::any_of(kAll, IsOfSame) ? 1 : 0;
                        continue;
                    }

                    const auto Count = static_cast<int32_t>(std::ranges::count_if(Hits, [](const EnemyHit& Each) { return Each.m_Flags != 0; }));
                    const bool IsRow = Next.m_Radius == 0.0f; // of balls: a single one has no last place, and nobody counts it
                    const bool IsRight = Strikes && Count == Next.m_Count && Hit.m_Flags == (Rages ? Next.m_FlagsInRage : Next.m_Flags) &&
                                         Hit.m_FirstPart == Next.m_FirstPart && Hit.m_Radius == Next.m_Radius && Hit.m_Life == Next.m_Life &&
                                         (!IsRow || (Hit.m_LastPart == Next.m_LastPart && Hit.m_BallCount == Next.m_BallCount));
                    WrongFrames += IsRight ? 0 : 1;
                }
            }

            CHECK(WrongFrames == 0);

            CAttacker::Hits Thrust;
            CHECK(pBoss->GetAttackHits(Thrust, static_cast<CActorVehicle::MotionNumber>(12), 90.0f));
            CHECK(Thrust[0].m_Offset.m_X == 0.35f * Side && std::fabs(Thrust[3].m_Offset.m_Z - 6.2f) < 0.0001f);
        }

        Actors.DeleteAll();
    }
}

/** @brief The two with the spears, as a script brings them. */
struct Two
{
    static constexpr int32_t kLife = 1000;
    static constexpr int32_t kIds[] = { 1, 2 };

    CActorHansel* m_pBosses[2] = {};
    uint32_t m_Blow = 0;

    Two(void)
    {
        static constexpr ActorMan::ClassNumber kClasses[] = { ActorMan::ClassNumber::Hansel, ActorMan::ClassNumber::HanselOther };

        for (size_t Index = 0; Index < std::size(m_pBosses); ++Index)
        {
            CActorHansel* const pBoss = static_cast<CActorHansel*>(ActorMan::GetInstance().Create(kClasses[Index], {}));
            m_pBosses[Index] = pBoss;
            SetNumbers(pBoss->GetNumbers(), kLife, 0, 0);
            pBoss->SetParameters(&pBoss->GetNumbers());
            CActorVehicle::Habits Habits = { .m_SightDistance = 20.0f, .m_SightAngle = 180.0f, .m_Eagerness = 100.0f, .m_BlowsToFall = 15 };
            Habits.m_LaterMarks = { 15, 15 };
            Habits.m_LifeShares = { 0.17f, 0.67f, 0.333f };
            pBoss->SetHabits(Habits, 0);
            pBoss->Begin();
            ScriptActors::GetInstance().Add(*pBoss, kIds[Index]);
        }
    }

    ~Two(void)
    {
        ActionMarkers::GetInstance().Clear();
        ScriptActors::GetInstance().Clear();
        ScriptCallbacks::GetInstance().Clear();
        ActorMan::GetInstance().DeleteAll();
        StateMessages::GetInstance().Update(1.0f);
    }

    Two(const Two&) = delete;
    Two& operator=(const Two&) = delete;

    void Tell(int32_t Phase) const
    {
        for (size_t Index = 0; Index < std::size(m_pBosses); ++Index)
        {
            m_pBosses[Index]->HandleScriptMessage(301, kIds[1 - Index]);
            m_pBosses[Index]->HandleScriptMessage(302, Phase);
        }
    }

    void Go(float Time, float FrameRate) const
    {
        const float Seconds = 1.0f / FrameRate;

        for (int32_t Frame = 0; Frame < static_cast<int32_t>(std::ceil(Time * FrameRate)); ++Frame)
        {
            StateMessages::GetInstance().Update(Seconds);

            for (CActorHansel* const pBoss : m_pBosses)
            {
                pBoss->ExecuteFourth(Seconds);
                pBoss->UpdateModel(Seconds);
            }

            ActionMarkers::GetInstance().Update(Seconds);
        }
    }

    DamageResult Strike(CActor& Whom, int32_t Life, const CActor& From)
    {
        DamageInfo Hit = MakePlainHit(Life, 0, 5);
        Hit.m_Blow = ++m_Blow;
        Hit.m_Attacker = From.GetHandle();
        DamageResult Result;
        Result.m_pHit = &Hit;
        Whom.MeetHit(Hit, Result, 0);
        Result.m_pHit = nullptr;

        return Result;
    }
};

/** @brief While both are there one holds its guard, and they change places at each sixth of the life. At 60 and 240 frames a second. */
static void TestTwoTakeTurns(void)
{
    Fighter Player;

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        Two Both;
        CActorHansel& First = *Both.m_pBosses[0];
        CActorHansel& Second = *Both.m_pBosses[1];

        CHECK(!First.BurnsInLight() && CActorSmallmanSword().BurnsInLight());

        // Statues: nothing hurts them, nobody aims at them, and they do not move.
        Both.Tell(0);
        Both.Go(0.5f, FrameRate);
        CHECK(First.GetAimPointCount() == 0 && Both.Strike(First, 100, Player).Has(DamageResult_None));
        CHECK(First.GetNumbers().GetLife() == Two::kLife);

        Both.Tell(1);
        Both.Go(0.5f, FrameRate);
        CHECK(!First.HasGuardUp() && !Second.HasGuardUp() && First.GetAimPointCount() == 1 && First.GetOther() == &Second);

        // However hard the blow, no more than a sixth goes before the other one has taken over.
        Both.Strike(First, 500, Player);
        CHECK(First.GetNumbers().GetLife() == 830 && std::fabs(First.GetLifeShare() - 0.915f) < 0.001f);
        Both.Go(3.0f, FrameRate);
        CHECK(First.HasGuardUp() && !Second.HasGuardUp());

        // The guard holds whatever comes, and a blade is thrown back.
        const DamageResult Held = Both.Strike(First, 500, Player);
        CHECK(Held.Has(DamageResult_InTime) && First.GetNumbers().GetLife() == 830);

        Both.Strike(Second, 500, Player);
        CHECK(Second.GetNumbers().GetLife() == 830);
        Both.Go(3.0f, FrameRate);
        CHECK(Second.HasGuardUp() && !First.HasGuardUp());

        // Now the second sixth, and so on.
        Both.Strike(First, 500, Player);
        CHECK(First.GetNumbers().GetLife() == 660);
    }
}

/** @brief Each part of the fight ends with a mark: broken in time the script goes on, else the boss gets up again. */
static void TestMarksOfTwo(void)
{
    static constexpr int32_t kMarkLife = 150;
    static constexpr float kMarkSeconds = 9.6f;

    /** @brief Nobody's, as there is no player here: its hits count for the player's. */
    class Striker final : public CActorBodyBase
    {
    public:
        const CActor* GetMaster(void) const noexcept override { return snow::PlayableManager::GetInstance().GetPlayer(); }
    };

    const Striker Player;
    ActionMarkers& Marks = ActionMarkers::GetInstance();
    ScriptCallbacks& Calls = ScriptCallbacks::GetInstance();

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        for (const bool IsInTime : { true, false })
        {
            Two Both;
            CActorHansel& First = *Both.m_pBosses[0];
            CActorHansel& Second = *Both.m_pBosses[1];
            const auto WaitFor = [&Calls](int32_t Message)
            {
                Calls.Add("Heard", Message, ScriptCallbacks::Kind::Message, ScriptCallbacks::Mode::Once, { static_cast<float>(Message) }, {});
            };
            const auto HasHeard = [&Calls](void)
            {
                Calls.Update({ .m_DeltaSeconds = 0.01f });

                return Calls.TakeNext(false).has_value();
            };

            Both.Tell(2);
            CHECK(First.GetNumbers().GetLife() == 670 && First.GetMood() == CActorHansel::Mood::Rages);
            Both.Go(1.0f, FrameRate);
            CHECK(Second.HasGuardUp() && !First.HasGuardUp());
            WaitFor(299);
            CHECK(!HasHeard());

            // The gauge shows both: 330 and 670 of 2000 are half, and the part ends at a third.
            Both.Strike(First, 300, Player);
            Both.Go(0.2f, FrameRate);
            CHECK(!Marks.IsOn(First));
            Both.Strike(First, 370, Player);
            Both.Go(6.0f, FrameRate);
            CHECK(Marks.IsOn(First) && Marks.GetMarkers().size() == 1 && Marks.GetMarkers()[0].m_MaxLife == kMarkLife);
            CHECK(HasHeard() && First.IsAlive());
            WaitFor(IsInTime ? 241 : 242);

            CActor* const pMark = CActor::Find(Marks.GetDummy());

            if (pMark == nullptr)
            {
                CHECK(false);

                return;
            }

            // Whatever strikes the boss itself is no help now.
            CHECK(Both.Strike(First, 300, Player).Has(DamageResult_None) && Marks.IsOn(First));

            if (IsInTime)
            {
                Both.Strike(*pMark, kMarkLife, Player);
                CHECK(!Marks.IsOn(First));
                Both.Go(1.0f, FrameRate);
                CHECK(HasHeard() && First.IsAlive());

                // The script says what comes next: the other one alone, without its guard.
                Both.Tell(3);
                Both.Go(1.0f, FrameRate);
                CHECK(!First.IsAlive() && !Second.HasGuardUp() && Second.GetMood() == CActorHansel::Mood::Rages);
                CHECK(Second.GetNumbers().GetLife() == 666);
            }
            else
            {
                Both.Go(kMarkSeconds * (1.0f - Marks.GetTimeShare()) + 0.1f, FrameRate);
                CHECK(!Marks.IsOn(First) && HasHeard());
                CHECK(First.IsAlive() && First.GetNumbers().GetLife() == Two::kLife / 5);
            }
        }
    }
}

/** @brief The class 43: what its blows have that those of the others do not (measured in the emulator, 0x1401C94E0), and its fight. */
static void TestGretel(void)
{
    static constexpr int32_t kLife = 1000;
    static constexpr float kSecondsOfMark = 9.6f;

    /** @brief Nobody's, as there is no player here: its hits count for the player's, by the kind of its master. */
    class Striker final : public CActorBodyBase
    {
    public:
        Striker(void) { SetKind(Kind_Player); }
    };

    const Striker Player;
    Fighter Other;
    ActorMan& Actors = ActorMan::GetInstance();
    ActionMarkers& Marks = ActionMarkers::GetInstance();
    auto* const pBoss = static_cast<CActorGretel*>(Actors.Create(ActorMan::ClassNumber::Gretel, {}));
    SetNumbers(pBoss->GetNumbers(), kLife, 0, 0);
    pBoss->SetParameters(&pBoss->GetNumbers());
    CActorVehicle::Habits Habits = { .m_SightDistance = 20.0f, .m_SightAngle = 180.0f, .m_Eagerness = 100.0f, .m_BlowsToFall = 10 };
    Habits.m_LaterMarks = { 10, 0 };
    pBoss->SetHabits(Habits, 0);
    pBoss->Begin();

    const auto GetHit = [pBoss](int32_t Motion, float Frame)
    {
        CAttacker::Hits Hits;
        const bool Strikes = pBoss->GetAttackHits(Hits, static_cast<CActorVehicle::MotionNumber>(Motion), Frame);

        return Strikes ? Hits[0] : EnemyHit{};
    };

    pBoss->SetMood(CActorHansel::Mood::Calm);
    CHECK(GetHit(12, 90.0f).m_Flags == 0x204 && GetHit(12, 90.0f).m_Offset.m_X == -0.35f);
    CHECK(GetHit(13, 125.0f).m_Flags == 0x206 && GetHit(13, 170.0f).m_Flags == 0x284 && GetHit(10, 125.0f).m_Flags == 0x204);
    CHECK(GetHit(65, 10.0f).m_Flags == 0x102 && GetHit(65, 10.0f).m_FirstPart == 52 && GetHit(65, 10.0f).m_Radius == 2.0f);
    CHECK(GetHit(14, 80.0f).m_Flags == 0x80 && GetHit(14, 80.0f).m_Radius == 1.5f);

    pBoss->SetMood(CActorHansel::Mood::Rages);
    CHECK(GetHit(12, 90.0f).m_Flags == 0x304 && GetHit(11, 85.0f).m_Flags == 0x20C && GetHit(13, 170.0f).m_Flags == 0x284);

    // When it jumps, its head strikes, and not hard; from the ground on in a larger ball.
    pBoss->SetJumping(true);
    CHECK(GetHit(14, 97.9f).m_Flags == 0 && GetHit(14, 98.0f).m_Flags == 0x102 && GetHit(14, 98.0f).m_Radius == 2.1f);
    CHECK(GetHit(14, 121.0f).m_Flags == 0 && GetHit(14, 126.0f).m_Life == 10 && GetHit(14, 128.0f).m_Flags == 0);
    CHECK(GetHit(14, 135.0f).m_Radius == 4.0f && GetHit(14, 135.0f).m_FirstPart == 53 && GetHit(14, 140.1f).m_Flags == 0);
    pBoss->SetJumping(false);

    uint32_t Blow = 0;
    const auto Strike = [&Blow](CActor& Whom, int32_t Life, const CActor& From)
    {
        DamageInfo Hit = MakePlainHit(Life, 0, 5);
        Hit.m_Blow = ++Blow;
        Hit.m_Attacker = From.GetHandle();
        DamageResult Result;
        Result.m_pHit = &Hit;

        return Whom.MeetHit(Hit, Result, 0);
    };
    const auto Go = [pBoss, &Marks](float Time)
    {
        static constexpr float kSeconds = 1.0f / 60.0f;

        for (int32_t Frame = 0; Frame < static_cast<int32_t>(std::ceil(Time / kSeconds)); ++Frame)
        {
            StateMessages::GetInstance().Update(kSeconds);
            pBoss->ExecuteFourth(kSeconds);
            pBoss->UpdateModel(kSeconds);
            Marks.Update(kSeconds);
        }
    };

    // It guards until the script lets it fight.
    pBoss->HandleScriptMessage(302, 1);
    Go(0.5f);
    CHECK(pBoss->HasGuardUp() && pBoss->GetNumbers().GetLife() == kLife);
    Strike(*pBoss, 100, Player);
    CHECK(pBoss->GetNumbers().GetLife() == kLife);
    pBoss->HandleScriptMessage(303, 0);
    Go(1.0f);
    CHECK(!pBoss->HasGuardUp() && pBoss->GetMood() == CActorHansel::Mood::Calm);

    // At four tenths there is a mark, but only if the player has struck.
    Strike(*pBoss, 900, Other);
    Go(0.5f);
    CHECK(pBoss->GetNumbers().GetLife() == 400 && !Marks.IsOn(*pBoss));
    Strike(*pBoss, 10, Player);
    Go(6.0f);
    CHECK(Marks.IsOn(*pBoss) && Marks.GetMarkers().size() == 1 && Marks.GetMarkers()[0].m_MaxLife == 100);
    Go(kSecondsOfMark);
    CHECK(!Marks.IsOn(*pBoss) && pBoss->GetNumbers().GetLife() == 600);

    pBoss->HandleScriptMessage(302, 2);
    Go(0.1f);
    CHECK(pBoss->GetMood() == CActorHansel::Mood::Rages && pBoss->GetNumbers().GetLife() == 400);
    Strike(*pBoss, 5000, Player);
    Go(6.0f);
    CHECK(pBoss->IsAlive() && Marks.IsOn(*pBoss));

    // In the end it lies there with a mark that waits, and then it is dead.
    Marks.Clear();
    pBoss->HandleScriptMessage(302, 3);
    Go(30.0f);
    CHECK(Marks.IsOn(*pBoss) && Marks.GetMarkers()[0].m_MaxLife == 2000 && Marks.GetTimeShare() == 0.0f);
    pBoss->HandleScriptMessage(302, 4);
    Go(0.5f);
    CHECK(!pBoss->IsAlive() && !Marks.IsOn(*pBoss));

    Marks.Clear();
    Actors.DeleteAll();
    StateMessages::GetInstance().Update(1.0f);
}

/** @brief Who is pushed goes as far at any frame rate, and stands in the end. */
static void TestPush(void)
{
    static constexpr float kPush = 0.7f;
    static constexpr float kRate = 0.07f;
    static constexpr float kSeconds = 3.0f;

    float Ways[2] = {};
    size_t Index = 0;

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        auto* const pWho = static_cast<CActorVehicle*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::Hansel, {}));
        pWho->SetPush({ 0.0f, 0.0f, kPush }, kRate);

        for (int32_t Frame = 0; Frame < static_cast<int32_t>(kSeconds * FrameRate); ++Frame)
        {
            pWho->UpdateModel(1.0f / FrameRate);
            Ways[Index] += pWho->GetWay().m_Z;
            pWho->DropWay();
        }

        CHECK(!tp::K_MATH::HasLength(pWho->GetPush()));
        ++Index;
        ActorMan::GetInstance().DeleteAll();
    }

    // Retail's steps sum up to the push by its rate, but for the last bit, which is too weak to count.
    CHECK(std::fabs(Ways[0] - kPush / kRate) < 0.5f && std::fabs(Ways[0] - Ways[1]) < 0.1f);
}

/** @brief The stripe behind a blade: a curve that goes through its points, a guess that goes on as before, and which blows have one. */
static void TestBladeTrail(void)
{
    const auto IsNear = [](const CVector& Left, const CVector& Right) { return tp::K_MATH::GetLength(Left - Right) < 0.0001f; };
    const std::array<CVector, 4> Points = { CVector{ 0.0f, 0.0f, 0.0f }, { 1.0f, 2.0f, 0.0f }, { 3.0f, 2.0f, 1.0f }, { 4.0f, 0.0f, 1.0f } };

    CHECK(IsNear(BladeTrail::GetOnCurve(Points, 0.0f), Points[1]) && IsNear(BladeTrail::GetOnCurve(Points, 1.0f), Points[2]));
    CHECK(BladeTrail::GetOnCurve(Points, 0.5f).m_Y > 2.0f); // over the two, as the others are below

    // Straight on, and round a circle: a quarter more, and as far as the last step and half of the one before, by 1.5.
    CHECK(IsNear(BladeTrail::GuessNext({}, { 1.0f, 0.0f, 0.0f }, { 2.0f, 0.0f, 0.0f }), { 3.0f, 0.0f, 0.0f }));
    CHECK(IsNear(BladeTrail::GuessNext({}, { 1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 1.0f }), { 0.0f, 0.0f, 1.0f }));
    CHECK(IsNear(BladeTrail::GuessNext({}, {}, {}), {}));

    const CActorSmallmanSword Sword;
    const CActorSmallmanArcher Archer;
    CAttacker::Trails Trails;
    const auto GetOf = [&Trails](const CActorVehicle& Who, int32_t Motion)
    { return Who.GetAttackTrails(Trails, static_cast<CActorVehicle::MotionNumber>(Motion)); };

    CHECK(GetOf(Sword, 14) && Trails[0].m_Effect == 227 && Trails[0].m_From == 46.0f && Trails[1].m_From == 65.0f && Trails[2].m_Effect == 0);
    CHECK(!GetOf(Sword, 11) && GetOf(Archer, 68) && Trails[0].m_To == 98.0f && Trails[1].m_Effect == 0 && !GetOf(Archer, 12));
}

/** @brief A ball that nobody sees: the script hears of each hit, how strong it was and whether it was magic. */
static void TestDamageDummy(void)
{
    static constexpr int32_t kId = 102;
    static constexpr CVector kPlace = { 0.0f, 1.5f, 3.0f };

    ScriptCallbacks& Calls = ScriptCallbacks::GetInstance();
    Calls.Clear();

    CMatrix Where;
    Where.SetColumn(tp::K_MATH::kTranslationColumn, kPlace);
    auto* const pDummy = dynamic_cast<CActorDamageDummy*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::DamageDummy, Where));

    if (pDummy == nullptr)
    {
        CHECK(false);

        return;
    }

    pDummy->SetUp(1.0f, "Struck");
    ScriptActors::GetInstance().Add(*pDummy, kId);
    CHECK(pDummy->GetHitBallCount() == 1 && pDummy->GetHitBallRadius(0) == 1.0f && (pDummy->GetKind() & CActor::Kind_Enemy) != 0);
    CHECK(tp::K_MATH::GetLength(pDummy->GetHitBallCenter(0) - kPlace) < 0.0001f);

    for (const bool IsMagic : { false, true })
    {
        DamageInfo Hit = MakePlainHit(IsMagic ? 7 : 12, 0, 5);
        Hit.m_Flags |= IsMagic ? DamageFlag_Magic_maybe : 0;
        Hit.m_Blow = IsMagic ? 2 : 1;
        DamageResult Result;
        Result.m_pHit = &Hit;
        CHECK(pDummy->MeetHit(Hit, Result, 0) && pDummy->IsAlive());

        const std::optional<ScriptCallbacks::Call> Told = Calls.TakeNext(false);
        CHECK(Told.has_value() && Told->m_Function == "Struck" && Told->m_Arguments.m_Count == 3);
        CHECK(Told.has_value() && Told->m_Arguments[0].GetInt() == kId && Told->m_Arguments[1].GetInt() == (IsMagic ? 7 : 12) &&
              Told->m_Arguments[2].GetInt() == (IsMagic ? 1 : 0));
    }

    Calls.Clear();
    ScriptActors::GetInstance().Clear();
    ActorMan::GetInstance().DeleteAll();
}

/** @brief Where somebody turns who has a wall or an edge ahead. The angles at the wall are the original's own, run in an emulator. */
static void TestWayBack(void)
{
    static constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kNear = 0.002f;
    static constexpr float kEighth = std::numbers::sqrt2_v<float> / 2.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Square = World.Load(MakeSquare()); // 10 metres to each side
    World.PlaceFixed(Square, CollisionGroup::Floor, {}, nullptr);

    auto* const pShade = static_cast<CActorVehicle*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::SmallmanSword, {}));
    const float Longest = 3.0f * pShade->GetRadius();

    const auto IsBack = [pShade](const CVector& Wanted)
    { return tp::K_MATH::GetLength(CStateBattlePatrol_Human::FindWayBack(*pShade) - Wanted) < kNear; };

    // In the middle the way is free; it looks along z.
    CHECK(IsBack({}));
    pShade->SetPosition({ 0.0f, 0.0f, 9.9f - Longest });
    CHECK(IsBack({}));

    // Before the edge it turns round, and along it, with the edge on its left, to the right.
    pShade->SetPosition({ 0.0f, 0.0f, 10.1f - Longest });
    CHECK(IsBack({ 0.0f, 0.0f, -1.0f }));
    pShade->SetPosition({ 9.9f, 0.0f, 0.0f });
    CHECK(IsBack({ -kEighth, 0.0f, kEighth }));

    // From a wall like a ball: the direction of its normal, and the one where it goes then.
    static constexpr float kCases[][2] = { { 180.0f, 180.0f }, { 151.4f, 122.7f }, { 208.6f, 237.3f } };
    pShade->SetPosition({});

    for (const auto& [Normal, Wanted] : kCases)
    {
        PlacedCollision Wall;
        World.PlaceMovable(Square, CollisionGroup::Wall, {}, Wall);
        CMatrix Place = tp::K_MATH::MakeRotationY(Normal * kDegree) * tp::K_MATH::MakeRotationX(90.0f * kDegree);
        Place.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 0.0f, 1.0f });
        World.Move(Wall, Place);

        CHECK(IsBack({ std::sin(Wanted * kDegree), 0.0f, std::cos(Wanted * kDegree) }));
        World.Remove(Wall);
    }

    ActorMan::GetInstance().DeleteAll();
    World.RemoveAll();
    World.Unload(Square);
}

/** @brief Who does nothing notices enemies from five times as far, turns to them and fights then; for its own kind it only makes room. */
static void TestPatrol(void)
{
    using Deed = CStateBattlePatrol_Human::Deed;

    static constexpr float kSeconds = 1.0f / 240.0f;
    static constexpr float kNear = 2.5f; // the distance of the small shades
    static constexpr float kFarther = 5.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    ActorMan& Actors = ActorMan::GetInstance();
    auto* const pShade = static_cast<CActorVehicle*>(Actors.Create(ActorMan::ClassNumber::SmallmanSword, {}));
    pShade->SetHabits({ .m_Eagerness = 50.0f }, 0);
    CHECK(pShade->GetNearDistance() == kNear);

    Fighter Other;
    Other.SetKind(CActor::Kind_Enemy);
    Other.SetPosition({ 0.2f, 0.0f, 1.4f });

    CStateBattlePatrol_Human Patrol;
    Patrol.Enter(*pShade);
    CHECK(pShade->GetNearDistance() == kNear * kFarther && (Patrol.GetDeed() == Deed::Stand || Patrol.GetDeed() == Deed::Wander));

    // Another shade, but not one too far away or beside it.
    const Deed Before = Patrol.GetDeed();
    const StateMessage Near = { .m_From = Other.GetHandle(), .m_To = pShade->GetHandle(), .m_Number = StateMessage::kNear };
    Other.SetPosition({ 0.2f, 0.0f, 1.6f });
    Patrol.HandleMessage(*pShade, Near);
    CHECK(Patrol.GetDeed() == Before);
    Other.SetPosition({ 1.2f, 0.0f, 0.5f });
    Patrol.HandleMessage(*pShade, Near);
    CHECK(Patrol.GetDeed() == Before);
    Other.SetPosition({ 0.2f, 0.0f, 1.4f });
    Patrol.HandleMessage(*pShade, Near);
    CHECK(Patrol.GetDeed() == Deed::TurnBack && pShade->FindTarget() == nullptr);

    // Somebody to fight, behind it.
    Other.SetKind(CActor::Kind_Player);
    Other.SetPosition({ 0.0f, 0.0f, -8.0f });
    Patrol.HandleMessage(*pShade, Near);
    CHECK(Patrol.GetDeed() == Deed::Notice && pShade->FindTarget() == &Other);

    float Taken = 0.0f;

    while (!Patrol.Execute(*pShade, kSeconds) && Taken < 5.0f)
    {
        pShade->GetSteering().Execute(kSeconds);
        pShade->GetSteering().LastUpdate(kSeconds);
        Taken += kSeconds;
    }

    // Nothing moves it here, so it has to wait for the end of its second.
    CHECK(Taken >= 1.0f && Taken <= 1.0f + 4.0f * kSeconds);
    Patrol.Exit(*pShade);
    CHECK(pShade->GetNearDistance() == kNear);

    Actors.DeleteAll();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief Who comes forth late is not there at first, then takes shape within a second, however long a picture lasts. */
static void TestComingForth(void)
{
    static constexpr float kWait = 0.5f; // seconds
    static constexpr float kShape = 1.0f;
    static constexpr float kNear = 0.03f;

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        const float Seconds = 1.0f / FrameRate;
        CActorVehicle Somebody(1);
        const auto Go = [&](float Time)
        {
            for (int32_t Frame = 0; Frame < static_cast<int32_t>(Time * FrameRate); ++Frame)
            {
                Somebody.UpdateModel(Seconds);
            }
        };

        Somebody.ComeForth(kWait, true);
        CHECK(!Somebody.IsShown() && !Somebody.IsSolid() && !Somebody.KeepsOthersOut() && Somebody.GetHitBallCount() == 0);

        Go(kWait + kShape / 2.0f);
        CHECK(Somebody.IsShown() && Somebody.IsSolid() && Somebody.GetHitBallCount() == 0);
        CHECK(std::fabs(Somebody.GetColorAlpha() - 0.5f) < kNear);

        Go(kShape / 2.0f + kNear);
        CHECK(Somebody.IsShown() && Somebody.GetHitBallCount() == 1 && Somebody.GetColorAlpha() == 1.0f);
    }
}

/** @brief Edges that light up: the wave, what covers what, and the end, at any frame rate. */
static void TestRimFlashes(void)
{
    static constexpr float kExact = 1.0e-4f;
    static constexpr float kNear = 0.02f;
    static constexpr int32_t kLoop = 1;
    static constexpr int32_t kOnce = 2;

    static constexpr snow::FlashWave kWave = { .m_Rise = 1.0f, .m_High = 0.5f, .m_Fall = 0.25f, .m_Low = 0.25f, .m_Power = 1.0f };
    CHECK(std::fabs(kWave.Get(0.5, 2.0f, 4.0f) - 3.0f) < kExact && kWave.Get(1.25, 2.0f, 4.0f) == 4.0f && kWave.Get(1.9, 2.0f, 4.0f) == 2.0f);
    CHECK(std::fabs(kWave.Get(1.625, 2.0f, 4.0f) - 3.0f) < kExact && std::fabs(kWave.Get(4.5, 2.0f, 4.0f) - 3.0f) < kExact);

    static constexpr snow::FlashWave kSteady = { .m_High = 1.0f };
    static constexpr snow::ModelRimFlashParam kLoops = { .m_Seconds = -1.0f,
                                                         .m_Rank = 1,
                                                         .m_FadeOutWhenStopped = 0.5f,
                                                         .m_HighColor = { 1.0f, 0.0f, 0.0f, 1.0f },
                                                         .m_Narrowness = { .m_High = 2.0f },
                                                         .m_Strength = { .m_High = 10.0f },
                                                         .m_Wave = kSteady };
    static constexpr snow::ModelRimFlashParam kShort = { .m_Seconds = 1.0f,
                                                         .m_Rank = 2,
                                                         .m_FadeOut = 0.5f,
                                                         .m_HighColor = { 0.0f, 1.0f, 0.0f, 1.0f },
                                                         .m_Narrowness = { .m_High = 4.0f },
                                                         .m_Strength = { .m_High = 20.0f },
                                                         .m_Wave = kSteady };

    for (const float FrameRate : { 60.0f, 240.0f })
    {
        snow::ModelRimFlashes Flashes;
        const auto Go = [&](float Seconds)
        {
            for (int32_t Frame = 0; Frame < static_cast<int32_t>(Seconds * FrameRate); ++Frame)
            {
                Flashes.Update(1.0f / FrameRate);
            }
        };

        CHECK(!Flashes.Get());
        Flashes.Play(kLoops, kLoop);
        Flashes.Play(kShort, kOnce);
        CHECK(Flashes.Get()->m_Color.m_Y == 20.0f && Flashes.Get()->m_Color.m_X == 0.0f && Flashes.Get()->m_Narrowness == 4.0f);

        // Half of the way out the one under it is half there.
        Go(0.75f);
        CHECK(std::fabs(Flashes.Get()->m_Narrowness - 3.0f) < 2.0f * kNear);

        Go(0.3f);
        CHECK(Flashes.Get()->m_Color.m_X == 10.0f && Flashes.Get()->m_Color.m_Y == 0.0f && Flashes.Get()->m_Narrowness == 2.0f);

        Flashes.Stop(kLoop, false);
        Go(0.25f);
        CHECK(std::fabs(Flashes.Get()->m_Narrowness - 1.5f) < kNear);

        Go(0.3f);
        CHECK(!Flashes.Get());
    }
}

/** @brief Whom the player aims at: the numbers are like the game's, but rounder. */
/** @brief The way of the sign from one target to the next takes as long at every rate of pictures. */
static void TestTargetMarkerWay(void)
{
    static constexpr float kHalfWay = 0.12f;
    static constexpr float kAsNear = 0.05f;

    const auto GetLeftAfter = [](float Seconds, float Step)
    {
        float Left = 1.0f;

        for (float Moved = Step; Moved < Seconds + Step / 2.0f; Moved += Step)
        {
            Left *= TargetMarker::GetWayLeft(Moved, Step);
        }

        return Left;
    };

    const float AtSixty = GetLeftAfter(kHalfWay, 1.0f / 60.0f);
    CHECK(AtSixty > 0.0f && AtSixty < 0.3f && std::fabs(GetLeftAfter(kHalfWay, 1.0f / 240.0f) - AtSixty) < kAsNear);
    CHECK(TargetMarker::GetWayLeft(0.24f, 1.0f / 60.0f) == 0.0f);
}

static void TestTargetFinder(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;

    using snow::TargetFinder;

    snow::TargetSpec Spec = {};
    Spec.m_StickWinsAngle = 1.0f;
    Spec.m_Reaches[0] = Spec.m_Reaches[1] = { 10.0f, 20.0f, { 0.0f, 0.0f, 0.0f } };
    Spec.m_ByAngle[0] = Spec.m_ByAngle[1] = { { 0.2f, 0.8f }, { 0.2f, 1.0f }, { 0.25f, 1.5f }, 0.1f, 1.0f, 0.1f, 1.0f };
    Spec.m_ByDistance[0] = Spec.m_ByDistance[1] = { { 1.0f, 4.0f }, 0.1f, 1.0f };
    Spec.m_SameHeightFactor = 1.0f;
    Spec.m_OtherHeightFactor = 0.1f;
    Spec.m_AttackerSeconds = 1.5f;
    Spec.m_StickAngle = 0.5f;
    Spec.m_LastHitSeconds = 1.0f;
    Spec.m_LastTargetSeconds = 0.5f;

    /** @brief Looks at all of them from behind, from high above. */
    class Eye final : public CCamera
    {
    public:
        void Calculate(bool /*IsActive*/, float /*Seconds*/) override
        {
            m_Matrix = MakeOrbit({}, 0.0f, 0.8f, 0.0f, 25.0f);
            m_FieldOfView = 1.0f;
        }
    };

    Eye Camera;
    CameraManager::GetInstance().Add(Camera);
    CameraManager::GetInstance().SetActive(Camera);
    CameraManager::GetInstance().Update(kSeconds);

    class Hunter final : public CActorBodyBase
    {
    public:
        Hunter(void)
        {
            SetKind(Kind_Player);
            m_WaistOffset = { 0.0f, 1.0f, 0.0f };
        }

        uint32_t GetTargets(void) const noexcept override { return Kind_Enemy; }
    };

    const Hunter Self;
    ActorMan& Actors = ActorMan::GetInstance();
    const auto Add = [&Actors](const CVector& Position)
    {
        CMatrix Place;
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Position);
        auto* const pMade = static_cast<CActorVehicle*>(Actors.Create(ActorMan::ClassNumber::MachomanLeader, Place));
        SetNumbers(pMade->GetNumbers(), 100, 0, 30);
        pMade->SetParameters(&pMade->GetNumbers());

        return pMade;
    };

    // Nearly straight ahead, to the left, and behind but near.
    CActorVehicle* const pAhead = Add({ 0.5f, 0.0f, 5.0f });
    CActorVehicle* const pLeft = Add({ 5.0f, 0.0f, 3.0f });
    CActorVehicle* const pBehind = Add({ 0.0f, 0.0f, -3.0f });

    TargetFinder Finder;
    CHECK(Finder.GetBest() == nullptr && !Finder.Lock());
    Finder.SetSpec(&Spec);
    TargetFinder::View View = { &Self, {}, {}, false };
    const auto IsBest = [&Finder](const CActor* pWho)
    { return Finder.GetBest() != nullptr && Finder.GetBest()->m_Actor == pWho->GetHandle(); };

    Finder.Update(View, kSeconds);
    CHECK(IsBest(pAhead) && !Finder.IsLocked());

    // The stick is worth more than the way the body looks, and whoever has hit the player more than that.
    View.m_Stick = { 1.0f, 0.0f, 0.5f };
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pLeft));
    Finder.Remember(*pBehind, TargetFinder::Reason::Attacker);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pBehind));
    View.m_Stick = {};

    for (int32_t Frame = 0; Frame < 120; ++Frame)
    {
        Finder.Update(View, kSeconds);
    }

    CHECK(IsBest(pAhead) || IsBest(pLeft));

    // Who is locked stays the one until they die; then it is the next one's turn.
    Finder.Lock(*pLeft);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pLeft) && Finder.IsLocked());
    Finder.RequestNext(1.0f);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pAhead) && Finder.IsLocked());
    pAhead->GetNumbers().SetFlag(ParameterSetAccessor::Flag_Alive, false);
    Finder.Update(View, kSeconds);
    Finder.Update(View, kSeconds);
    CHECK(!IsBest(pAhead) && Finder.IsLocked());
    Finder.Unlock();
    Finder.Update(View, kSeconds);
    CHECK(!Finder.IsLocked() && Finder.GetBest() != nullptr);

    // Who bears a mark is no target, but the mark is. A lock goes over to it, and back to its bearer when it is gone.
    ActionMarkers& Marks = ActionMarkers::GetInstance();
    Finder.Lock(*pLeft);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pLeft) && Finder.IsLocked());
    Marks.Make({ .m_Radius = 0.5f, .m_MaxLife = 100 });
    Marks.Start(*pLeft, 8.0f);
    Finder.Update(View, kSeconds);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(CActor::Find(Marks.GetDummy())) && Finder.IsLocked());
    Marks.End();
    Finder.Update(View, kSeconds);
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pLeft) && Finder.IsLocked());

    // Too far away for a lock, unless a script does away with the distance for those who are no bosses.
    Finder.SetFreeOfRange(TargetFinder::Free::AllButBosses);
    pLeft->SetPosition({ 0.0f, 0.0f, 60.0f });
    Finder.Update(View, kSeconds);
    CHECK(IsBest(pLeft) && Finder.IsLocked());
    Finder.SetFreeOfRange(TargetFinder::Free::Bosses);
    Finder.Update(View, kSeconds);
    Finder.Update(View, kSeconds);
    CHECK(!IsBest(pLeft));

    Finder.Clear();
    CHECK(Finder.GetBest() == nullptr);
    Actors.DeleteAll();
    CameraManager::GetInstance().Remove(Camera);
}

static void TestBattleStatus(void)
{
    static constexpr float kSeconds = 0.5f;

    using State = snow::BattleStatus::State;

    snow::BattleStatusSetting Setting = {};
    Setting.m_CalmSeconds = 2.0f;
    Setting.m_Angles[0] = Setting.m_Angles[1] = 0.5f;
    Setting.m_Heights[0] = Setting.m_Heights[1] = 4.0f;
    Setting.m_Near = { { 0.0f, 0.0f, 12.0f }, 16.0f, 1.0f };
    Setting.m_Battle = { { 0.0f, 0.0f, 6.0f }, 8.0f, 1.0f };

    snow::BattleStatus& Status = snow::BattleStatus::GetInstance();
    Status.Clear();
    Fighter Player;
    CActor* const pNobody = ActorMan::GetInstance().Create(ActorMan::ClassNumber::Event, {});
    Status.Update(&Setting, &Player, kSeconds);
    CHECK(Status.GetState() == State::None);

    // Somebody who is no enemy does not count, wherever they are.
    pNobody->SetPosition({ 0.0f, 0.0f, 6.0f });
    Status.Update(&Setting, &Player, kSeconds);
    CHECK(Status.GetState() == State::None);
    ActorMan::GetInstance().Remove(*pNobody, true);

    // Whoever is hit makes a fight of it, which is over a while after nobody is left.
    const Fighter Enemy;
    Status.Meet(Enemy, &Setting);
    CHECK(Status.GetState() == State::Battle);

    for (int32_t Step = 0; Step < 4; ++Step)
    {
        Status.Update(&Setting, &Player, kSeconds);
        CHECK(Status.GetState() == State::Battle);
    }

    for (int32_t Step = 0; Step < 4; ++Step)
    {
        Status.Update(&Setting, &Player, kSeconds);
    }

    CHECK(Status.GetState() == State::None);
    Status.Meet(Player, nullptr);
    CHECK(Status.GetState() == State::None);
    Status.Clear();
}

/** @brief The rungs, who may climb, and the way to a place; the numbers are worked out by hand from what was read. */
static void TestLadderNumbers(void)
{
    const auto IsNear = [](float Left, float Right) { return std::fabs(Left - Right) < 1.0e-4f; };

    // 5.05 m: ten rungs, for a rest of 0.05 m is no rung of its own. 5.2 m: eleven.
    const Ladder Short = { { 0.0f, 0.0f, 5.0f }, { 0.0f, 5.05f, 5.0f }, { 0.0f, 0.0f, -1.0f }, 1, true };
    const Ladder Long = { { 0.0f, 1.0f, 5.0f }, { 0.0f, 6.2f, 5.0f }, { 0.0f, 0.0f, -1.0f }, 2, true };
    CHECK(Short.FindRung({}).m_Count == 10 && IsNear(Short.FindRung({}).m_Height, 0.505f));
    CHECK(Long.FindRung({}).m_Count == 11 && Long.FindRung({}).m_Index == 0);
    CHECK(Short.FindRung({ 0.0f, 0.25f, 0.0f }).m_Index == 0 && Short.FindRung({ 0.0f, 0.26f, 0.0f }).m_Index == 1);
    CHECK(Short.FindRung({ 0.0f, 99.0f, 0.0f }).m_Index == 9);
    CHECK(IsNear(Long.FindRung({ 0.0f, 2.0f, 0.0f }).m_Place.m_Y, 1.0f + 2.0f * 5.2f / 11.0f));
    CHECK(IsNear(Short.GetDistance({ 3.0f, 2.0f, 1.0f }), 5.0f) && IsNear(Short.GetDistance({ 0.0f, 8.05f, 1.0f }), 5.0f));

    Ladders& All = Ladders::GetInstance();
    All.Set({ Short });
    const CVector Before = { 0.0f, 0.0f, 4.2f };
    const CVector Behind = { 0.0f, 5.05f, 5.6f };
    const CVector Ahead = { 0.0f, 0.0f, 1.0f };
    const CVector Back = { 0.0f, 0.0f, -1.0f };

    CHECK(All.Find(Before, Ahead, false) != nullptr && All.Find(Before, Ahead, true) != nullptr);
    CHECK(All.Find(Before, {}, false) == nullptr && All.Find(Before, Back, false) == nullptr);
    CHECK(All.Find({ 0.0f, 0.0f, 3.9f }, Ahead, false) == nullptr); // 0.8 m from where it looks for one
    CHECK(All.Find(Before, { 0.8f, 0.0f, 0.6f }, false) == nullptr); // too far aside
    CHECK(All.Find(Behind, Back, false) != nullptr && All.Find(Behind, Back, true) == nullptr);

    All.SetEnabled(1, false);
    CHECK(All.Find(Before, Ahead, false) == nullptr && !All.IsEnabled(1));
    All.SetEnabled(1, true);
    CHECK(All.IsEnabled(1) && !All.IsEnabled(2));
    All.Clear();

    // One metre at a quarter of the rest in a frame, but never less than 0.05 m: 1, 0.75, 0.5625, ... and then it is there.
    static constexpr float kFrame = 1.0f / 60.0f;
    CMatrix Goal;
    Goal.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 0.0f, 0.0f });
    snow::PlaceMover Mover;
    Mover.Start({}, Goal, 0.25f);
    CHECK(Mover.Update(kFrame) && Mover.IsGoing() && IsNear(Mover.GetPosition().m_X, 0.25f));
    CHECK(Mover.Update(kFrame) && IsNear(Mover.GetPosition().m_X, 0.4375f));
    int32_t Frames = 2;

    while (Mover.IsGoing() && Frames < 100)
    {
        Mover.Update(kFrame);
        ++Frames;
    }

    CHECK(Frames == 9 && Mover.GetPosition().m_X == 1.0f && !Mover.Update(kFrame));
}

/** @brief On a ladder without motions: up from below, off by a button, out of the air onto it, and down to the ground. */
static void TestLadder(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kMost = 200;

    using snow::command::WaitForever;
    using snow::command::WaitTime;

    const auto Wait = [](int32_t Frames) { return ActionFile::Make(WaitTime::kType, Frames); };

    ActionFile Lists;

    for (const char* const pName : { "ladder_fitting", "ladder_up_begin_l", "ladder_up_l", "ladder_catch_l", "ladder_slide_begin_l",
                                     "ladder_slide_begin_r", "ladder_slide_stop", "ladder_slide_land" })
    {
        Lists.Add(pName, { Wait(3) });
    }

    for (const char* const pName : { "ladder_up_stay_l", "ladder_up_stay_r", "ladder_down_stay_l", "ladder_slide_loop", "ladder_release" })
    {
        Lists.Add(pName, { ActionFile::Make(WaitForever::kType) });
    }

    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;
    Runner.m_Gravity = 1.0f;
    Runner.m_Walk.m_StickLength = 0.1f;
    Runner.m_Run.m_StickLength = Runner.m_Dash.m_StickLength = 0.5f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);
    Ladders::GetInstance().Set({ { { 0.0f, 0.0f, 0.5f }, { 0.0f, 5.0f, 0.5f }, { 0.0f, 0.0f, -1.0f }, 7, true } });

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.AddActions(*Actions);
    Player.PlaceAt({}, true);

    PlayerInput Input;
    const auto Go = [&Player, &Input](void)
    {
        Player.SetInput(Input, kSeconds);
        Player.PrepareExecute(kSeconds);
        Player.Execute(kSeconds);
        Player.UpdateModel(kSeconds);
        Player.LastUpdate(kSeconds);
        Input.m_bJumpPressed = false;
        Input.m_bUsePressed = false;
    };
    const auto GoUntil = [&Go, &Player](const char* Action)
    {
        for (int32_t Frame = 0; Frame < kMost && !Player.IsActionPlaying(Action); ++Frame)
        {
            Go();
        }

        return Player.IsActionPlaying(Action);
    };

    CHECK(Player.GetRate(snow::Rate::Stick) == 1.0f && Player.GetRate(snow::Rate::Gravity) == 1.0f);

    // From below. The hand changes with each step.
    Input.m_Move = { 0.0f, 1.0f };
    CHECK(GoUntil("ladder_fitting") && Player.IsOnLadder() && !Player.CollidesWithLevel() && !Player.IsSolid());
    CHECK(Player.GetRate(snow::Rate::Stick) == 0.0f);
    CHECK(GoUntil("ladder_up_begin_l"));
    Input.m_Move = {};
    CHECK(GoUntil("ladder_up_stay_l") && std::fabs(Player.GetPosition().m_Z - 0.5f) < 1.0e-4f);
    Input.m_Move = { 0.0f, 1.0f };
    CHECK(GoUntil("ladder_up_l"));
    Input.m_Move = {};
    CHECK(GoUntil("ladder_up_stay_r") && Player.GetPosition().m_Y == 0.0f && !Player.IsInAir());

    // Off it. Nothing pushes here, so the player stands where the ladder does.
    Input.m_bUsePressed = true;
    CHECK(GoUntil("ladder_release") && Player.IsOnLadder() && !Player.IsHeldByLadder() && Player.CollidesWithLevel());

    // Out of the air. Half a metre is a rung, and it is caught on one.
    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 3.1f, 0.1f });
    Player.ResetStatus();
    Player.PlaceAt(Place, false);
    Go();
    CHECK(!Player.IsOnLadder() && Player.IsInAir());
    Input.m_Move = { 0.0f, 1.0f };
    CHECK(GoUntil("ladder_catch_l") && Player.IsHeldByLadder());
    Input.m_Move = {};
    CHECK(GoUntil("ladder_up_stay_l"));
    const float Height = Player.GetPosition().m_Y;
    CHECK(Height > 1.0f && std::fabs(Height * 2.0f - std::round(Height * 2.0f)) < 1.0e-3f);

    // Down as long as the stick says so: it stops at a rung, and then goes on to the ground.
    Input.m_Move = { 0.0f, -1.0f };
    CHECK(GoUntil("ladder_slide_loop"));
    Input.m_Move = {};
    CHECK(GoUntil("ladder_slide_stop") && GoUntil("ladder_down_stay_l"));
    const float Stopped = Player.GetPosition().m_Y;
    CHECK(Stopped < Height && Stopped > 0.4f && std::fabs(Stopped * 2.0f - std::round(Stopped * 2.0f)) < 1.0e-3f);
    Input.m_Move = { 0.0f, -1.0f };
    CHECK(GoUntil("ladder_slide_land"));
    Input.m_Move = {};

    for (int32_t Frame = 0; Frame < kMost && Player.IsOnLadder(); ++Frame)
    {
        Go();
    }

    Go();
    CHECK(!Player.IsOnLadder() && Player.CollidesWithLevel() && Player.IsSolid() && !Player.IsInAir());
    CHECK(Player.GetRate(snow::Rate::Stick) == 1.0f && Player.GetRate(snow::Rate::TurnSpeed) == 1.0f);
    CHECK(std::fabs(Player.GetPosition().m_Y) < 1.0e-3f);

    // A hit takes the player off it.
    snow::DamageSpec Spec = {};
    Fighter Enemy;
    Player.SetDamageSpec(Spec);
    Input.m_Move = { 0.0f, 1.0f };
    CHECK(GoUntil("ladder_up_begin_l") && Player.IsOnLadder());
    Input.m_Move = {};
    DamageInfo Hit = MakeBlow(Enemy, 1, CActor::Kind_Player);
    Hit.m_Point = Player.GetWaist();
    CActor* const Others[] = { &Player };
    DamageMan::ExecuteHit(Hit, Others);
    Go();
    CHECK(!Player.IsOnLadder() && Player.CollidesWithLevel());
    Player.ResetStatus();
    Player.PlaceAt({}, true);
    Go();

    // A ladder that a script takes away holds nobody.
    Input.m_Move = { 0.0f, 1.0f };
    CHECK(GoUntil("ladder_up_begin_l"));
    Ladders::GetInstance().SetEnabled(7, false);
    Go();
    CHECK(!Player.IsOnLadder());

    Ladders::GetInstance().Clear();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief The hand at a door: to its place, the leaf in the frame in which the motion begins, no walls, and then everything as before. */
static void TestDoor(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kMost = 200;
    static constexpr float kExact = 1.0e-4f;

    using snow::command::WaitTime;

    ActionFile Lists;
    Lists.Add("door_open_ready", { ActionFile::Make(WaitTime::kType, 100) });
    Lists.Add("door_open_01", { ActionFile::Make(WaitTime::kType, 30) });

    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;
    Runner.m_Gravity = 1.0f;
    Runner.m_Walk.m_StickLength = 0.1f; // or it runs without the stick
    Runner.m_Run.m_StickLength = Runner.m_Dash.m_StickLength = 0.5f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    const auto IsAt = [](const CVector& Place, const CVector& Wanted) { return tp::K_MATH::GetLength(Place - Wanted) < kExact; };

    // Either side faces the door, which looks along +z here. Two leaves are opened from the middle.
    CActorDoor Door(1);
    const tp::K_MATH::CMatrix Behind = Door.GetStandPlace(0);
    const tp::K_MATH::CMatrix Before = Door.GetStandPlace(1);
    CHECK(IsAt(Behind.GetColumn(tp::K_MATH::kTranslationColumn), { 0.5f, 0.0f, -0.891957f }));
    CHECK(IsAt(Before.GetColumn(tp::K_MATH::kTranslationColumn), { 0.5f, 0.0f, 0.891957f }));
    CHECK(IsAt(Behind.GetColumn(tp::K_MATH::kForwardColumn), { 0.0f, 0.0f, 1.0f }));
    CHECK(IsAt(Before.GetColumn(tp::K_MATH::kForwardColumn), { 0.0f, 0.0f, -1.0f }));

    CActorDoor Wide(2);
    Wide.Prepare("door_b");
    CHECK(Wide.HasTwoLeaves() && IsAt(Wide.GetStandPlace(1).GetColumn(tp::K_MATH::kTranslationColumn), { 0.0f, 0.0f, 0.917869f }));

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.AddActions(*Actions);
    tp::K_MATH::CMatrix Start;
    Start.SetColumn(tp::K_MATH::kTranslationColumn, { -0.3f, 0.0f, -1.8f });
    Player.PlaceAt(Start, true);

    const auto Go = [&Player](void)
    {
        Player.SetInput({}, kSeconds);
        Player.PrepareExecute(kSeconds);
        Player.Execute(kSeconds);
        Player.UpdateModel(kSeconds);
        Player.LastUpdate(kSeconds);
    };

    const ActorMessage Asks = { ActorMessage::kOpensDoor, &Door, 0 };
    Go();
    CHECK(Player.HasFreeHands() && Player.HandleMessage(Asks) == 1);
    Go();
    CHECK(!Player.HasFreeHands() && !Player.CollidesWithLevel() && !Player.IsSolid());
    CHECK(Player.IsActionPlaying("door_open_ready") && !Door.IsOpen());
    CHECK(Player.HandleMessage(Asks) == 0); // the hands are at a door already

    int32_t Frames = 0;

    for (; Frames < kMost && !Player.IsActionPlaying("door_open_01"); ++Frames)
    {
        CHECK(!Door.IsOpen());
        Go();
    }

    CHECK(Frames > 5 && Frames < 60);
    CHECK(Door.IsOpen() && IsAt(Player.GetPosition(), { 0.5f, 0.0f, -0.891957f }));
    CHECK(!Player.CollidesWithLevel() && Player.GetRate(snow::Rate::Stick) == 0.0f);

    // A fight is over at once for whoever goes through, but not while somebody is near.
    snow::BattleStatusSetting Setting = {};
    Setting.m_CalmSeconds = 100.0f;
    Setting.m_Angles[0] = Setting.m_Angles[1] = 0.5f;
    Setting.m_Heights[0] = Setting.m_Heights[1] = 4.0f;
    Setting.m_Near = { { 0.0f, 0.0f, 12.0f }, 16.0f, 1.0f };
    Setting.m_Battle = { { 0.0f, 0.0f, 6.0f }, 8.0f, 1.0f };

    tp::K_MATH::CMatrix Ahead;
    Ahead.SetColumn(tp::K_MATH::kTranslationColumn, { 0.0f, 0.0f, 20.0f });
    auto* const pEnemy = static_cast<CActorVehicle*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::MachomanLeader, Ahead));
    SetNumbers(pEnemy->GetNumbers(), 100, 0, 30);
    pEnemy->SetParameters(&pEnemy->GetNumbers());

    snow::BattleStatus& Status = snow::BattleStatus::GetInstance();
    Status.Clear();
    Status.Meet(*pEnemy, &Setting);
    Status.Update(&Setting, &Player, kSeconds);
    CHECK(Status.GetState() == snow::BattleStatus::State::Battle);

    ActorMan::GetInstance().Remove(*pEnemy, true);
    Status.Update(&Setting, &Player, kSeconds);
    CHECK(Status.GetState() == snow::BattleStatus::State::None);
    Status.Clear();

    for (Frames = 0; Frames < kMost && !Player.HasFreeHands(); ++Frames)
    {
        Go();
    }

    CHECK(Frames >= 28 && Frames <= 32);
    CHECK(Player.CollidesWithLevel() && Player.IsSolid() && Player.GetRate(snow::Rate::Stick) == 1.0f);

    ActionTargets::GetInstance().RemoveOf(Wide.GetHandle());
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief A door stays shut as long as somebody of its group is in its area, and a lock counts for itself. */
static void TestGuardedDoor(void)
{
    static constexpr int32_t kArea = 6602;
    static constexpr int32_t kGroup = 71;
    static constexpr int32_t kOtherGroup = 72;
    static constexpr float kSeconds = 1.0f / 60.0f;

    ActorMan& Actors = ActorMan::GetInstance();
    ActionTargets& Targets = ActionTargets::GetInstance();
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    snow::PlayableManager& Playable = snow::PlayableManager::GetInstance();
    Targets.Clear();
    Callbacks.Clear();
    Callbacks.AddLevelArea({ kArea, false, false, {}, {}, { 5.0f, 5.0f, 5.0f } });
    std::unique_ptr<snow::ActorPlayable> pBefore = Playable.Exchange(std::make_unique<snow::ActorPlayable>());

    auto* const pDoor = static_cast<CActorDoor*>(Actors.Create(ActorMan::ClassNumber::Door, {}));
    pDoor->Prepare("door_a");
    CHECK(Targets.GetTargets().size() == 1);

    const auto CanBeUsed = [pDoor, &Targets](void)
    {
        pDoor->Execute(kSeconds);

        return !Targets.GetTargets().empty();
    };

    const auto Stand = [](CActor& Actor, const CVector& Place)
    {
        CMatrix Matrix;
        Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        Actor.SetMatrix(Matrix);
    };

    CActor* const pGuard = Actors.Create(ActorMan::ClassNumber::SmallmanSword, {});
    CActor* const pOther = Actors.Create(ActorMan::ClassNumber::SmallmanSword, {});
    ScriptActors::GetInstance().SetId(*pGuard, kGroup);
    ScriptActors::GetInstance().SetId(*pOther, kOtherGroup);
    CHECK(CanBeUsed()); // nobody has told it whom to wait for

    pDoor->HandleMessage({ CActorDoor::Message_Guard, nullptr, kArea, kGroup });
    CHECK(!CanBeUsed());
    pDoor->HandleMessage({ ActorMessage::kUsed });
    CHECK(!pDoor->IsOpen());

    // Out of the area, and back into it. The other one stands there all the time and does not count.
    Stand(*pGuard, { 20.0f, 0.0f, 0.0f });
    CHECK(CanBeUsed());
    Stand(*pGuard, {});
    CHECK(!CanBeUsed());

    // A lock stays when the guard has gone.
    pDoor->HandleMessage({ CActorDoor::Message_Lock, nullptr, 1 });
    Actors.Remove(*pGuard, true);
    CHECK(!CanBeUsed());
    pDoor->HandleMessage({ CActorDoor::Message_Lock, nullptr, 0 });
    CHECK(CanBeUsed());

    Targets.Clear();
    Callbacks.Clear();
    Actors.DeleteAll();
    Playable.Exchange(std::move(pBefore));
}

/** @brief The markers over what can be used: how large, where, and what the button does there. */
static void TestActionTargetMarkers(void)
{
    static constexpr float kNear = 0.0001f;
    using Markers = ActionTargetMarkers;

    // As large as the file has it up to ten metres, then larger with the distance, but not without an end.
    CHECK(Markers::GetSize(0.0f) == 1.0f && Markers::GetSize(3.0f) == 1.0f && Markers::GetSize(10.0f) == 1.0f);
    CHECK(std::fabs(Markers::GetSize(15.0f) - 1.5f) < kNear && Markers::GetSize(25.0f) == 2.5f && Markers::GetSize(400.0f) == 2.5f);

    CHECK(Markers::GetSize(400.0f, 1.25f) == 1.25f && Markers::GetSize(1.0f, 1.25f) == 1.0f); // a script's own limit

    CHECK(Markers::GetActionText(0) == 11000000 && Markers::GetActionText(1) == 11000100 && Markers::GetActionText(12) == 11001200);
    CHECK(Markers::GetActionText(11) == 0 && Markers::GetActionText(15) == 0);
    CHECK(Markers::GetActionText(-1) == 0 && Markers::GetActionText(19) == 0);

    // Over somebody's middle, and over the top of a block.
    ActorMan& Actors = ActorMan::GetInstance();
    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { 3.0f, 1.0f, 2.0f });
    auto* const pBox = static_cast<CActorBox*>(Actors.Create(ActorMan::ClassNumber::Box, Place));
    pBox->Prepare("box020-stonetemple");
    CHECK(tp::K_MATH::GetLength(pBox->GetMarkerPlace() - CVector{ 3.0f, 3.4f, 2.0f }) < kNear);
    Actors.DeleteAll();
    ActionTargets::GetInstance().Clear();
}

/** @brief A shaking pad: it grows, stays, and fades; the strongest one counts, and more than four at once push out the shortest. */
static void TestPadShakes(void)
{
    static constexpr float kNear = 0.0001f;
    using snow::PadShakes;

    PadShakes& Pad = PadShakes::GetInstance();
    Pad.StopAll();

    PadShakeParam Row = {};
    Row.m_LowStrength = 0.8f;
    Row.m_LowRise = 0.2f;
    Row.m_LowFall = 0.4f;
    Row.m_HighStrength = 0.5f;
    Row.m_Seconds = 1.0f;
    Pad.Play(Row);
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.0f);

    Pad.Update(0.1f, false);
    CHECK(std::fabs(Pad.GetStrength(PadShakes::Motor_Low) - 0.4f) < kNear && Pad.GetStrength(PadShakes::Motor_High) == 0.5f);
    Pad.Update(0.8f, false);
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.8f && Pad.GetStrength(PadShakes::Motor_High) == 0.5f);
    Pad.Update(0.5f, false);
    CHECK(std::fabs(Pad.GetStrength(PadShakes::Motor_Low) - 0.4f) < kNear && Pad.GetStrength(PadShakes::Motor_High) == 0.0f);
    Pad.Update(0.3f, false);
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.0f);

    // One that goes on until it is stopped, and stronger ones for a moment.
    PadShakeParam Other = {};
    Other.m_LowStrength = 0.2f;
    Other.m_Seconds = 0.1f;
    Other.m_bGoesOn = 1;
    Pad.Play(Other);
    Other.m_LowStrength = 0.9f;
    Other.m_bGoesOn = 0;

    for (int32_t Count = 0; Count < 6; ++Count)
    {
        Pad.Play(Other);
    }

    Pad.Update(0.05f, false);
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.9f);
    Pad.Update(5.0f, false);
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.2f);
    Pad.StopAll();
    CHECK(Pad.GetStrength(PadShakes::Motor_Low) == 0.0f);
}

/** @brief A camera with a lever: as far as the stick is out, at any frame rate, and back again. */
static void TestCameraLever(void)
{
    static constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kNear = 0.002f; // radians
    static constexpr float kLong = 4.0f;   // seconds
    static constexpr CameraLever::Range kMost = { 20.0f * kDegree, 10.0f * kDegree };

    CMatrix Camera;
    Camera.SetColumn(tp::K_MATH::kTranslationColumn, { 1.0f, 2.0f, 3.0f });
    CameraLever Lever;

    const auto Hold = [&Lever](const StickInput& Hands, float Seconds, float FramesPerSecond = 60.0f)
    {
        for (float Time = 0.0f; Time < Seconds; Time += 1.0f / FramesPerSecond)
        {
            Lever.Update(Hands, 1.0f / FramesPerSecond);
        }
    };
    const auto Looks = [&](float Yaw, float Pitch)
    {
        const CMatrix Turned = Lever.Turn(Camera, kMost);
        const tp::K_MATH::CVector Ahead = Turned.GetColumn(tp::K_MATH::kForwardColumn);

        return Turned.GetColumn(tp::K_MATH::kTranslationColumn).m_Y == 2.0f && std::fabs(CCamera::GetYawOf(Ahead) - Yaw) < kNear &&
               std::fabs(CCamera::GetPitchOf(Ahead) - Pitch) < kNear;
    };

    Hold({ 1.0f, 0.0f }, kLong);
    CHECK(Looks(0.0f, 0.0f)); // nobody has allowed it
    Lever.SetOn(true);
    Hold({ 1.0f, 0.0f }, kLong);
    CHECK(Looks(-kMost.m_Yaw, 0.0f));
    Hold({ 0.0f, 1.0f }, kLong);
    CHECK(Looks(0.0f, -kMost.m_Pitch));
    Hold({ 0.1f, 0.0f }, kLong);
    CHECK(Looks(0.0f, 0.0f)); // too little

    Lever.SetRates(0.5f, 9.0f);
    Hold({ -1.0f, -1.0f }, kLong);
    CHECK(Looks(kMost.m_Yaw * 0.5f, kMost.m_Pitch * 4.0f));
    Lever.Reset();
    CHECK(Looks(0.0f, 0.0f));

    Hold({ 1.0f, 0.0f }, 0.25f, 30.0f);
    const float Slow = CCamera::GetYawOf(Lever.Turn(Camera, kMost).GetColumn(tp::K_MATH::kForwardColumn));
    Lever.Reset();
    Hold({ 1.0f, 0.0f }, 0.25f, 240.0f);
    CHECK(std::fabs(Slow - CCamera::GetYawOf(Lever.Turn(Camera, kMost).GetColumn(tp::K_MATH::kForwardColumn))) < 0.01f);

    PlayerInput Input;
    Input.m_LookMouse = { 15.0f, 90.0f };
    const StickInput Hands = CameraLever::GetHands(Input, 1.0f / 60.0f);
    CHECK(std::fabs(Hands.m_X - 0.5f) < 1.0e-5f && Hands.m_Y == -1.0f);
}

/** @brief The collar opens for a head that turns to it, and goes down for one that looks down over it. */
static void TestPlayerCollar(void)
{
    static constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;

    const auto Is = [](float Above, float Aside, float Down, float Open)
    {
        const snow::PlayerCollar::Turn Goal = snow::PlayerCollar::GetGoal(Above * kDegree, Aside * kDegree);

        return std::fabs(Goal.m_Down - Down * kDegree) < 1.0e-5f && std::fabs(Goal.m_Open - Open * kDegree) < 1.0e-5f;
    };

    CHECK(Is(0.0f, 0.0f, 0.0f, -18.0f) && Is(0.0f, 7.5f, 0.0f, 0.0f) && Is(0.0f, 40.0f, 0.0f, 30.0f));
    CHECK(Is(0.0f, -6.0f, 0.0f, 0.0f)); // turned away from it
    CHECK(Is(-15.0f, 20.0f, 42.5f, 30.0f) && Is(-30.0f, 20.0f, 85.0f, 30.0f) && Is(-30.0f, 7.5f, 42.5f, 0.0f));
    CHECK(Is(-30.0f, -6.0f, 0.85f, 0.0f));
}

/** @brief The player's hands in a talk: they wait, make a gesture while the player speaks, and are free again when it is over. */
static void TestTalkingPlayer(void)
{
    static constexpr float kSeconds = 1.0f / 60.0f;
    static constexpr int32_t kGestureFrames = 10;

    using snow::command::RaiseFlag;
    using snow::command::WaitForever;
    using snow::command::WaitTime;

    ActionFile Lists;
    Lists.Add("stay", { ActionFile::Make(WaitForever::kType) });
    Lists.Add("talk_stay", { ActionFile::Make(WaitForever::kType) });
    Lists.Add("talk_play", { ActionFile::Make(WaitTime::kType, kGestureFrames), Raise(RaiseFlag::Flag_GestureMayStop),
                             ActionFile::Make(WaitForever::kType) });

    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    const LevelTable Levels;
    auto Save = std::make_unique<GameSaveData>();
    Save->Reset();
    CPlayerParam Numbers(0, *Save);
    Numbers.SetSpec(Levels.Get());

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;
    Runner.m_Walk.m_StickLength = 0.1f;
    Runner.m_Run.m_StickLength = Runner.m_Dash.m_StickLength = 0.5f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    Player.SetParameters(&Numbers);
    Player.AddActions(*Actions);
    Player.PlaceAt({}, true);
    CActor Other;

    const auto Go = [&Player](int32_t Frames)
    {
        for (int32_t Frame = 0; Frame < Frames; ++Frame)
        {
            Player.SetInput({}, kSeconds);
            Player.PrepareExecute(kSeconds);
            Player.Execute(kSeconds);
            Player.UpdateModel(kSeconds);
            Player.LastUpdate(kSeconds);
        }
    };
    const auto Tell = [&](int32_t Message, int32_t Value = 0) { return Player.HandleMessage({ Message, &Other, Value }); };

    // The hands belong to the talk, from when it begins until it is over.
    Go(2);
    CHECK(Player.CanBeginSpecial());
    Tell(ActorMessage::kTalkBegins);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_stay") && !Player.CanBeginSpecial());

    // Who only listens stays as they are; who speaks makes a gesture, which goes on to where it may stop.
    Tell(ActorMessage::kTalksWith, 1);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_stay"));
    Tell(ActorMessage::kTalksWith);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_play"));
    Tell(ActorMessage::kVoiceEnds);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_play"));
    Go(kGestureFrames);
    CHECK(Player.IsActionPlaying("talk_stay"));

    // A script can forbid it.
    TalkGestures::Forbid(TalkGestures::Who::Player, true);
    Tell(ActorMessage::kTalksWith);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_stay"));
    TalkGestures::Forbid(TalkGestures::Who::Player, false);

    Tell(ActorMessage::kTalkEnds);
    Go(2);
    CHECK(!Player.IsActionPlaying("talk_stay") && Player.CanBeginSpecial());

    // Whom a script leads turns to the talk as soon as they only stand, and the script lets go of them.
    Player.DoForScript({ .m_Kind = snow::ScriptAction::Kind::Stand });
    Tell(ActorMessage::kTalkBegins);
    Tell(ActorMessage::kTalksWith);
    CHECK(Player.IsLedByScript());
    Go(2);
    CHECK(!Player.IsLedByScript() && Player.IsActionPlaying("talk_play"));
    Tell(ActorMessage::kTalkEnds);
    Go(2);
    CHECK(Player.CanBeginSpecial());

    // Nobody can speak to a player who is in the air, or whose status a script is about to change.
    CHECK(Tell(ActorMessage::kPersonTalks) == 0);
    Go(2);
    CHECK(Player.IsActionPlaying("talk_stay"));
    Tell(ActorMessage::kPersonIsDone);
    Go(2);
    CHECK(!Player.IsActionPlaying("talk_stay"));
    World.RemoveAll();
}

/** @brief Shades lose life in the light, percent by percent, at any frame rate; people and crates do not. */
static void TestShineAreas(void)
{
    static constexpr int32_t kArea = 6601;
    static constexpr float kRate = 0.05f;

    ActorMan& Actors = ActorMan::GetInstance();
    ShineAreas& Shine = ShineAreas::GetInstance();
    ScriptCallbacks& Callbacks = ScriptCallbacks::GetInstance();
    Callbacks.Clear();
    Callbacks.AddLevelArea({ kArea, false, false, {}, {}, { 5.0f, 5.0f, 5.0f } });

    const auto Make = [&Actors](ActorMan::ClassNumber Class, const CVector& Place)
    {
        EnemyParam Row = {};
        Row.m_Life = 1000;
        CMatrix Matrix;
        Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        auto* const pMade = static_cast<CActorVehicle*>(Actors.Create(Class, Matrix));
        pMade->GetNumbers().Set(Row, true);
        pMade->SetParameters(&pMade->GetNumbers());

        return pMade;
    };

    CActorVehicle* const pInside = Make(ActorMan::ClassNumber::SmallmanSword, {});
    CActorVehicle* const pOutside = Make(ActorMan::ClassNumber::SmallmanSword, { 20.0f, 0.0f, 0.0f });
    CActorVehicle* const pCrate = Make(ActorMan::ClassNumber::CrateSmall, {});
    const auto Wait = [&Shine](float Seconds, int32_t FramesPerSecond)
    {
        for (int32_t Frame = 0; Frame < static_cast<int32_t>(std::lround(Seconds * static_cast<float>(FramesPerSecond))); ++Frame)
        {
            Shine.Update(1.0f / static_cast<float>(FramesPerSecond));
        }
    };

    Shine.Set(kArea, kRate);
    Wait(2.1f, 60);
    CHECK(pInside->GetNumbers().GetLife() == 900 && pOutside->GetNumbers().GetLife() == 1000 && pCrate->GetNumbers().GetLife() == 1000);
    Wait(2.0f, 240);
    CHECK(pInside->GetNumbers().GetLife() == 800);

    // The areas are where the shade is now, and the light is everywhere else.
    Shine.Reverse();
    Wait(2.1f, 60);
    CHECK(pInside->GetNumbers().GetLife() == 800 && pOutside->GetNumbers().GetLife() == 900);

    pOutside->GetNumbers().SetFlag(ParameterSetAccessor::Flag_KeepsLife, true);
    Wait(2.0f, 60);
    CHECK(pOutside->GetNumbers().GetLife() == 900);
    pOutside->GetNumbers().SetFlag(ParameterSetAccessor::Flag_KeepsLife, false);
    Wait(18.2f, 60);
    CHECK(!pOutside->IsAlive() && pInside->IsAlive());

    Shine.Remove(kArea);
    Shine.Clear();
    Callbacks.Clear();
    Actors.DeleteAll();
}

/** @brief A block can be used from each of its sides, and not from a corner; where the player stands for it, and who can hold it. */
static void TestPushedBox(void)
{
    static constexpr float kNear = 0.001f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    ActorMan& Actors = ActorMan::GetInstance();
    ActionTargets& Targets = ActionTargets::GetInstance();
    Targets.Clear();
    auto* const pBox = static_cast<CActorBox*>(Actors.Create(ActorMan::ClassNumber::Box, {}));
    pBox->Prepare("box020-stonetemple");
    CHECK(pBox->GetHalfEdge() == 1.0f && Targets.GetTargets().size() == 1 && Targets.GetTargets()[0].m_bHasFourSides);

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;

    snow::ActorPlayable Player;
    Player.SetRunnerSpec(Runner);
    const auto Stand = [&Player](const CVector& Place)
    {
        CMatrix Matrix = tp::K_MATH::MakeRotationY(CCamera::GetYawOf(CVector() - Place));
        Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        Player.PlaceAt(Matrix, false);
        const CMatrix& Where = Player.GetMatrix();
        ActionTargets::GetInstance().Update(&Where, 0.3f, false);

        return ActionTargets::GetInstance().GetCurrent() != nullptr;
    };

    static constexpr CVector kSides[] = { { 1.4f, 0.0f, 0.1f }, { -1.4f, 0.0f, 0.1f }, { 0.1f, 0.0f, 1.4f }, { 0.1f, 0.0f, -1.4f } };

    for (const CVector& Side : kSides)
    {
        CHECK(Stand(Side));
        const std::optional<CMatrix> Place = pBox->FindStand(Player);
        CHECK(Place.has_value());

        if (Place)
        {
            // A metre and a half from its middle, and with the face to it.
            const CVector Where = Place->GetColumn(tp::K_MATH::kTranslationColumn);
            const CVector Ahead = Place->GetColumn(tp::K_MATH::kForwardColumn);
            CHECK(std::fabs(tp::K_MATH::GetLength(Where) - 1.5f) < kNear);
            CHECK(tp::K_MATH::GetLength(Where + Ahead * 1.5f) < kNear);
        }
    }

    CHECK(!Stand({ 1.0f, 0.0f, 1.0f }) && !Stand({ 2.5f, 0.0f, 0.0f }));

    // Without a model it has no motion for it, and a script can take it away from the player.
    CHECK(Stand({ 1.4f, 0.0f, 0.0f }) && !pBox->BeginStep(Player, true, true));
    pBox->HandleMessage({ 53 });
    CHECK(!Stand({ 1.4f, 0.0f, 0.0f }));
    pBox->HandleMessage({ 52 });
    CHECK(Stand({ 1.4f, 0.0f, 0.0f }));
    pBox->HandleScriptMessage(426, 0);
    pBox->HandleScriptMessage(425, 1);
    CHECK(!Stand({ 1.4f, 0.0f, 0.0f }));

    // Whoever is gone is no target any more.
    auto* const pSmall = static_cast<CActorBox*>(Actors.Create(ActorMan::ClassNumber::Box, {}));
    pSmall->Prepare("box010");
    CHECK(pSmall->GetHalfEdge() == 0.5f && Stand({ 1.0f, 0.0f, 0.0f }));
    Actors.Remove(*pSmall);
    CHECK(!Stand({ 1.0f, 0.0f, 0.0f }) && Targets.GetTargets().empty());

    Actors.DeleteAll();
    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief Which two walks go together, by hand from what was read: shares of the middle, and what counts as there. */
static void TestGuardWalk(void)
{
    using enum snow::WalkWay;

    static constexpr float kDegree = 0.017453293f;

    const auto Is = [](float Degrees, bool HasDiagonals, snow::WalkWay First, snow::WalkWay Second, float SecondShare)
    {
        const snow::WalkMix Mix = snow::GuardWalk::Choose(Degrees * kDegree, HasDiagonals);

        return Mix.m_First == First && Mix.m_Second == Second && std::fabs(Mix.m_SecondShare - SecondShare) < 1.0e-4f &&
               std::fabs(Mix.m_FirstShare + Mix.m_SecondShare - 1.0f) < 1.0e-5f;
    };

    // Left is positive. With eight ways there are two in between: ahead to the left, and back to the right.
    CHECK(Is(0.5f, true, Front, FrontLeft, 0.0f) && Is(-0.5f, true, Front, Right, 0.0f));
    CHECK(Is(-45.0f, true, Front, Right, 0.5f) && Is(-89.5f, true, Front, Right, 1.0f));
    CHECK(Is(23.0f, true, Front, FrontLeft, 0.5f) && Is(46.0f, true, Front, FrontLeft, 1.0f));
    CHECK(Is(54.0f, true, LeftFront, Left, 0.0f) && Is(72.0f, true, LeftFront, Left, 0.5f));
    CHECK(Is(135.0f, true, Left, Back, 0.5f) && Is(179.5f, true, Left, Back, 1.0f));
    CHECK(Is(-110.5f, true, Right, RightBack, 0.5f) && Is(-134.0f, true, Right, RightBack, 1.0f));
    CHECK(Is(-136.0f, true, BackRight, Back, 0.0f) && Is(-159.5f, true, BackRight, Back, 0.5f));

    // And with four of them there is none.
    CHECK(Is(45.0f, false, Front, Left, 0.5f) && Is(-45.0f, false, Front, Right, 0.5f));
    CHECK(Is(135.0f, false, Left, Back, 0.5f) && Is(-135.0f, false, Right, Back, 0.5f));

    // The pace of the game goes to 0.3 within 0.1 s, evenly, and is as before when the action is over.
    snow::GameSpeed& Speed = snow::GameSpeed::GetInstance();
    Speed.Start(0.3f, 0.1f, snow::GameSpeed::Until::State);
    Speed.Update(0.05f);
    CHECK(std::fabs(Speed.GetRate() - 0.65f) < 1.0e-5f);
    Speed.Update(0.05f);
    Speed.End(snow::GameSpeed::Until::Action);
    CHECK(Speed.GetRate() == 0.3f);
    Speed.End(snow::GameSpeed::Until::State);
    CHECK(Speed.GetRate() == 1.0f);
}

/** @brief The player turns to where the stick points, all the way, however many pictures a second there are. */
static void TestTurnAtAnyFrameRate(void)
{
    static constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2.0f;
    static constexpr float kNearlyThere = 0.01f; // radians
    static constexpr float kSeconds = 2.0f;
    static constexpr float kFrameRates[] = { 30.0f, 60.0f, 144.0f, 240.0f };

    ActionFile Lists;
    Lists.Add("run_f", { ActionFile::Make(snow::command::WaitForever::kType) });
    const std::vector<uint8_t> Bytes = Lists.Write();
    const auto Actions = LoadActions(Bytes);

    snow::RunnerSpec Runner = {};
    Runner.m_WaistHeight = 0.7f;
    Runner.m_Radius = 0.3f;
    Runner.m_Gravity = 1.0f;
    Runner.m_Walk.m_StickLength = 0.1f;
    Runner.m_Run.m_StickLength = Runner.m_Dash.m_StickLength = 0.5f;

    Runner.m_Walk.m_TurnSpeed = Runner.m_Run.m_TurnSpeed = Runner.m_Dash.m_TurnSpeed = 10.0f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    CollisionMeshes Floor = World.Load(MakeSquare());
    World.PlaceFixed(Floor, CollisionGroup::Floor, {}, nullptr);

    for (const float FrameRate : kFrameRates)
    {
        snow::ActorPlayable Player;
        Player.SetRunnerSpec(Runner);
        Player.AddActions(*Actions);
        Player.PlaceAt({}, true);

        PlayerInput Input;
        Input.m_Move = { 1.0f, 0.0f };
        const float FrameSeconds = 1.0f / FrameRate;

        for (int32_t Frame = 0; Frame < static_cast<int32_t>(kSeconds * FrameRate); ++Frame)
        {
            Player.SetInput(Input, FrameSeconds);
            Player.PrepareExecute(FrameSeconds);
            Player.Execute(FrameSeconds);
            Player.UpdateModel(FrameSeconds);
            Player.LastUpdate(FrameSeconds);
        }

        const float Missing = std::fabs(std::fabs(Player.GetYaw()) - kQuarterTurn);

        if (Missing >= kNearlyThere)
        {
            printf("at %.0f pictures a second the turn stops %.3f radians short\n", FrameRate, Missing);
        }

        CHECK(Missing < kNearlyThere);
    }

    World.RemoveAll();
    World.Unload(Floor);
}

/** @brief Who bleeds from what, and where the blood falls. The numbers are those of 0x140186410, 0x1406C7B90 and 0x1401920A0. */
static void TestBlood(void)
{
    static constexpr int32_t kDraws = 2000;
    static constexpr float kRadians = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kLittle = 0.0001f;

    using snow::HitBlood;

    snow::command::DamageHitSpec Spec = {};
    DamageInfo Hit;
    CHECK(HitBlood::Bleeds(Hit));
    Hit.m_Number = 7;
    CHECK(!HitBlood::Bleeds(Hit));
    Hit.m_Number = 9;
    CHECK(HitBlood::Bleeds(Hit));
    Hit.m_Flags = DamageFlag_Magic_maybe;
    CHECK(!HitBlood::Bleeds(Hit));

    // A blow out of an action says it itself, whatever else it is.
    Hit.m_pSpec = &Spec;
    CHECK(!HitBlood::Bleeds(Hit));
    Spec.m_bBleeds = 1;
    CHECK(HitBlood::Bleeds(Hit));

    int32_t Dry[3] = {};
    int32_t Least[3] = { 99, 99, 99 };
    int32_t Most[3] = {};
    static constexpr uint32_t kStrengths[3] = { 0, DamageFlag_Middle, DamageFlag_Heavy };

    for (int32_t Draw = 0; Draw < kDraws; ++Draw)
    {
        for (size_t Strength = 0; Strength < std::size(kStrengths); ++Strength)
        {
            Hit.m_Flags = kStrengths[Strength];
            const int32_t Count = HitBlood::DrawStainCount(Hit);

            if (Count == 0)
            {
                ++Dry[Strength];
                continue;
            }

            Least[Strength] = std::min(Least[Strength], Count);
            Most[Strength] = std::max(Most[Strength], Count);
        }

        const float Left = HitBlood::DrawStainAngle(1.0f) / kRadians;
        const float Right = HitBlood::DrawStainAngle(-1.0f) / kRadians;
        const float Around = HitBlood::DrawStainAngle(3.752f) / kRadians; // more than half a turn: it is to the other side
        const float Ahead = HitBlood::DrawStainAngle(0.0f) / kRadians;
        CHECK(Left >= 20.0f - kLittle && Left <= 90.0f + kLittle);
        CHECK(Right <= -20.0f + kLittle && Right >= -90.0f - kLittle);
        CHECK(Around <= -20.0f + kLittle);
        CHECK(std::fabs(Ahead) <= 20.0f + kLittle);
    }

    CHECK(Least[0] == 2 && Most[0] == 3);
    CHECK(Least[1] == 2 && Most[1] == 4);
    CHECK(Least[2] == 3 && Most[2] == 5);
    CHECK(Dry[2] == 0);
    CHECK(std::abs(Dry[0] - kDraws * 7 / 10) < kDraws / 20);
    CHECK(std::abs(Dry[1] - kDraws * 4 / 10) < kDraws / 20);

    // An action may stain the ground so often and no more.
    snow::command::ReserveGroundBlood Command = {};
    snow::GroundBloodWish Wish;
    CHECK(Wish.HasLeft());
    Command.m_Limit = 1;
    Wish.Set(Command);
    CHECK(Wish.HasLeft());
    Wish.CountOne();
    CHECK(!Wish.HasLeft());
    Wish.Set(Command);
    CHECK(!Wish.HasLeft());
    Command.m_bBeginsAnew = 1;
    Wish.Set(Command);
    CHECK(Wish.HasLeft());
    Wish.CountOne();
    Wish.End();
    CHECK(Wish.HasLeft() && Wish.GetCommand() == nullptr);
    Command.m_Limit = -1;
    Wish.Set(Command);
    Wish.CountOne();
    CHECK(Wish.HasLeft());
}

int main(void)
{
    TestFormula();
    TestNumbers();
    TestPlayerNumbers();
    TestShapes();
    TestHitBoxes();
    TestTwoFighters();
    TestShield();
    TestPlayerIsHit();
    TestDamageMan();
    TestCrate();
    TestAttackKeys();
    TestCancels();
    TestHitStop();
    TestSwingLevels();
    TestBlow();
    TestGuard();
    TestBattleStatus();
    TestTargetFinder();
    TestTargetMarkerWay();
    TestLargeShade();
    TestQuarters();
    TestOtherSmallShades();
    TestFreeSides();
    TestChancesAtAnyFrameRate();
    TestHitOnBody();
    TestGrappleBlows();
    TestGiantsBlows();
    TestGiantKeepsLife();
    TestGiantsMark();
    TestBlowsOfTwo();
    TestTwoTakeTurns();
    TestMarksOfTwo();
    TestGretel();
    TestPush();
    TestBladeTrail();
    TestDamageDummy();
    TestWayBack();
    TestPatrol();
    TestComingForth();
    TestRimFlashes();
    TestLadderNumbers();
    TestLadder();
    TestDoor();
    TestActionTargetMarkers();
    TestGuardedDoor();
    TestPadShakes();
    TestCameraLever();
    TestPlayerCollar();
    TestTalkingPlayer();
    TestShineAreas();
    TestPushedBox();
    TestGuardWalk();
    TestTurnAtAnyFrameRate();
    TestBlood();

    printf("combat_tests: %d failures\n", s_Failures);

    return s_Failures;
}
