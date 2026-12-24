#include "game/CActorHasScript.h"
#include "game/ScriptActors.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorKinds.h"
#include "game/CActorEagle.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorPartner.h"
#include "game/CScriptMan.h"
#include "game/CollisionWorld.h"
#include "game/CompanionMan.h"
#include "game/EnemyGroups.h"
#include "game/EnemyParam.h"
#include "game/GameDifficult.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/ScriptCallbacks.h"
#include "libtp/fwk/ResourceManager.h"

/** @brief The sheets of a kind and the columns that matter here; read at the addresses in ScriptActors::Put. */
struct ActorSheets
{
    const char* m_pMapSheet; // null for people, whom scripts name by their own number
    const char* m_pGameSheet;
};

static constexpr ActorSheets kSheets[] = {
    { nullptr, "unique_npc_base" },
    { "npc", "common_npc_base" },
    { "enemy", "enemy_base" },
};

static constexpr int32_t kNumberColumn = 0;
static constexpr int32_t kNameColumn = 1;

// Of unique_npc_base, by the way from its columns (0x14041F8F0) into the actor's own copy (0x1402A4490, read).
static constexpr int32_t kPartsColumn = 2;
static constexpr int32_t kInnerViewColumn = 6; // how far and, as a full angle in degrees, how wide they see
static constexpr int32_t kOuterViewColumn = 8;
static constexpr int32_t kTalkDistanceColumn = 10;
static constexpr int32_t kStandMotionColumn = 11;
static constexpr int32_t kTalkMotionColumn = 12;
static constexpr int32_t kNoTurnColumn = 14;
static constexpr int32_t kLifeColumn = 15; // what they do by themselves, where, and how far or how long
static constexpr int32_t kLifePlaceColumn = 16;
static constexpr int32_t kLifeSizeColumn = 17;

/** @brief Two columns: as wide to the sides as up and down. 0x14019D1C0 (read). */
static ViewCone ReadView(const ScriptTable& Table, int32_t Sheet, int32_t Row, int32_t Column) noexcept
{
    static constexpr float kHalfRadiansPerDegree = 0.5f * std::numbers::pi_v<float> / 180.0f;

    const float HalfAngle = Table.GetFloat(Sheet, Row, Column + 1) * kHalfRadiansPerDegree;

    return { Table.GetFloat(Sheet, Row, Column), HalfAngle, HalfAngle };
}

static bool IsSameName(std::string_view Left, std::string_view Right) noexcept
{
    return std::equal(Left.begin(), Left.end(), Right.begin(), Right.end(), [](unsigned char First, unsigned char Second)
                      { return tolower(First) == tolower(Second); });
}

/** @brief The row with a number in its first column, or -1. */
static int32_t FindRow(const ScriptTable& Table, int32_t Sheet, int32_t Number) noexcept
{
    for (int32_t Row = 0; Row < Table.GetRowCount(Sheet); ++Row)
    {
        if (Table.GetInt(Sheet, Row, kNumberColumn) == Number)
        {
            return Row;
        }
    }

    return -1;
}

ScriptActors& ScriptActors::GetInstance(void)
{
    static ScriptActors s_Instance;

    return s_Instance;
}

void ScriptActors::LoadModel(std::string_view Name)
{
    // Without the game's own table, as in tools and tests, nobody can come.
    if (Name.empty() || FindModel(Name) != nullptr || !CScriptMan::GetInstance().GetGameTable().IsValid())
    {
        return;
    }

    std::string FileName(Name);
    std::transform(FileName.begin(), FileName.end(), FileName.begin(),
                   [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    // A list in the program (0x141101BC0) says for 289 names in which folder they are; ours looks where the file is.
    static constexpr const char* kFolders[] = { "snow/chara/", "snow/obj/" };
    tp::res::AssetArchiveContainer& Archives = tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives();
    Model New;
    New.m_Name = Name;

    for (const char* const pFolder : kFolders)
    {
        const std::string Path = pFolder + FileName;

        if (Archives.Find(tp::fnd::HashTextPtr(Path.c_str())).m_pFile != nullptr)
        {
            New.m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, Path.c_str());
            break;
        }
    }

    if (!New.m_Pack)
    {
        capgras::Log("there is no model %s", New.m_Name.c_str());
    }

    if (const ActorKind* const pKind = FindActorKind(Name); pKind != nullptr && !pKind->m_Motions.empty())
    {
        New.m_Program = AssetManager::GetInstance().Load(AssetManager::Owner::Script,
                                                         CActorHasScript::GetProgramFile(pKind->GetProgram()).c_str());
    }

    m_Models.push_back(std::move(New));
}

void ScriptActors::LoadModelsOfTable(void)
{
    const ScriptTable& Map = CScriptMan::GetInstance().GetTable(CScriptMan::Table_Map);
    const ScriptTable& Game = CScriptMan::GetInstance().GetGameTable();

    for (const Kind What : { Kind::Enemy, Kind::Common })
    {
        const ActorSheets& Names = kSheets[static_cast<size_t>(What)];
        const int32_t Sheet = Map.FindSheet(Names.m_pMapSheet);
        const int32_t GameSheet = Game.FindSheet(Names.m_pGameSheet);

        for (int32_t Row = 0; Row < Map.GetRowCount(Sheet); ++Row)
        {
            const std::string_view Name = Map.GetText(Sheet, Row, kNameColumn);

            // Only those that the game knows, which has their names in the first column.
            for (int32_t Known = 0; Known < Game.GetRowCount(GameSheet); ++Known)
            {
                if (IsSameName(Game.GetText(GameSheet, Known, kNumberColumn), Name))
                {
                    LoadModel(Name);
                    break;
                }
            }
        }
    }

    const int32_t People = Map.FindSheet("npc_entry");

    for (int32_t Row = 0; Row < Map.GetRowCount(People); ++Row)
    {
        LoadModel(FindEntry(Kind::Unique, Map.GetInt(People, Row, kNumberColumn)).m_Name);
    }
}

bool ScriptActors::IsLoading(void) const noexcept
{
    return std::any_of(m_Models.begin(), m_Models.end(),
                       [](const Model& Asked) { return (Asked.m_Pack && Asked.m_Pack->IsLoading()) ||
                                                       (Asked.m_Program && Asked.m_Program->IsLoading()); });
}

ScriptActors::Entry ScriptActors::FindEntry(Kind What, int32_t Number) const noexcept
{
    const ActorSheets& Names = kSheets[static_cast<size_t>(What)];
    const CScriptMan& Scripts = CScriptMan::GetInstance();
    const ScriptTable& Table = What == Kind::Unique ? Scripts.GetGameTable() : Scripts.GetTable(CScriptMan::Table_Map);
    const int32_t Sheet = Table.FindSheet(What == Kind::Unique ? Names.m_pGameSheet : Names.m_pMapSheet);
    const int32_t Row = FindRow(Table, Sheet, Number);
    Entry Found;
    Found.m_Name = Table.GetText(Sheet, Row, kNameColumn);

    if (What == Kind::Unique)
    {
        Found.m_Motion = Table.GetText(Sheet, Row, kStandMotionColumn);
        Found.m_TalkMotion = Table.GetText(Sheet, Row, kTalkMotionColumn);
        Found.m_bTurnsToTalk = Table.GetInt(Sheet, Row, kNoTurnColumn) == 0;
        Found.m_TalkDistance = Table.GetFloat(Sheet, Row, kTalkDistanceColumn);
        Found.m_InnerView = ReadView(Table, Sheet, Row, kInnerViewColumn);
        Found.m_OuterView = ReadView(Table, Sheet, Row, kOuterViewColumn);
        Found.m_Parts = Table.GetInt(Sheet, Row, kPartsColumn);
        Found.m_Plan.m_Kind = static_cast<LifePlan::Kind>(Table.GetInt(Sheet, Row, kLifeColumn));
        Found.m_Plan.m_Place = Table.GetInt(Sheet, Row, kLifePlaceColumn);
        Found.m_Plan.m_Size = Table.GetFloat(Sheet, Row, kLifeSizeColumn);
    }

    return Found;
}

const ScriptActors::Model* ScriptActors::FindModel(std::string_view Name) const noexcept
{
    const auto Found =
        std::find_if(m_Models.begin(), m_Models.end(), [Name](const Model& Asked) { return IsSameName(Asked.m_Name, Name); });

    return Found != m_Models.end() ? &*Found : nullptr;
}

/** @brief The motion with this name, else one in which somebody stands, else the first that is one. */
static int32_t FindMotion(const ActorMotion& Motion, std::string_view Name)
{
    static constexpr const char* kStanding[] = { "_01_stay^lo_01", "_01_stay^lo" };
    static constexpr float kShortest = 2.0f;

    if (const int32_t Named = Motion.Find(Name); Named != tp::mot::MotionPackages::kNoMotion)
    {
        return Named;
    }

    for (const char* const pStanding : kStanding)
    {
        if (const int32_t Usual = Motion.Find(pStanding); Usual != tp::mot::MotionPackages::kNoMotion)
        {
            return Usual;
        }
    }

    const tp::mot::MotionPackages& Motions = Motion.GetMotions();

    for (int32_t Index = 0; Index < Motions.GetCount(); ++Index)
    {
        const tp::mot::Cmf Data = Motions.Get(Index);

        if (Data.IsValid() && static_cast<float>(Data.GetFrameCount()) >= kShortest)
        {
            return Index;
        }
    }

    return tp::mot::MotionPackages::kNoMotion;
}

CActorModelBase* ScriptActors::Make(std::string_view Name, ActorMan::ClassNumber Class, const tp::K_MATH::CMatrix& Place) const
{
    // Without the game's own table, as in tools and tests, nobody can come.
    if (!CScriptMan::GetInstance().GetGameTable().IsValid())
    {
        return nullptr;
    }

    const Model* const pModel = FindModel(Name);

    if (pModel == nullptr || !pModel->m_Pack || !pModel->m_Pack->IsReady())
    {
        capgras::Log("the script wants \"%s\", whose model is not there", std::string(Name).c_str());
        return nullptr;
    }

    ActorMan& Actors = ActorMan::GetInstance();
    auto* const pActor = static_cast<CActorModelBase*>(Actors.Create(Class, Place));

    if (!pActor->SetModel(pModel->m_Pack))
    {
        capgras::Log("%s has no model", pModel->m_Name.c_str());
        Actors.Remove(*pActor);
        return nullptr;
    }

    pActor->PlaceAt(Place, false);

    return pActor;
}

/** @brief Plays a motion for good. @return its number */
static int32_t PlayStanding(CActorModelBase& Actor, std::string_view Motion)
{
    if (!Actor.GetMotion().IsCreated())
    {
        return tp::mot::MotionPackages::kNoMotion;
    }

    const int32_t Standing = FindMotion(Actor.GetMotion(), Motion);

    if (Standing != tp::mot::MotionPackages::kNoMotion)
    {
        tp::mot::MotionOrder Order;
        Order.m_Motion = Standing;
        Order.m_bLoops = true;
        Actor.Play(0, Order);
    }

    return Standing;
}

/** @brief The same place on the nearest floor over it or under it, if there is one. The first part of 0x14041ED60 (read). */
static tp::K_MATH::CMatrix FindNearestFloor(const tp::K_MATH::CMatrix& Place)
{
    static constexpr float kReach = 100.0f; // 0x140D4F0B8
    static constexpr float kUnder = 0.01f;  // 0x140D4F030
    static constexpr float kAbove = 0.1f;   // 0x140D4F044

    CollisionWorld& World = CollisionWorld::GetInstance();
    const tp::K_MATH::CVector Position = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    CollisionHit Nearest;

    // Each question begins a little under the floor that the last one has found, until there is none left above.
    for (float Start = kReach; Start > kUnder;)
    {
        const CollisionHit Next = World.CheckFloor(Position, Start, Start);

        if (!Next.m_bHit)
        {
            break;
        }

        Nearest = Next;
        Start = Next.m_Point.m_Y - Position.m_Y - kUnder;
    }

    const CollisionHit Below = World.CheckFloor(Position, kAbove, kReach);

    if (Below.m_bHit &&
        (!Nearest.m_bHit || fabsf(Position.m_Y - Below.m_Point.m_Y) <= fabsf(Position.m_Y - Nearest.m_Point.m_Y)))
    {
        Nearest = Below;
    }

    tp::K_MATH::CMatrix Result = Place;

    if (Nearest.m_bHit)
    {
        Result.SetColumn(tp::K_MATH::kTranslationColumn, Nearest.m_Point);
    }

    return Result;
}

/**
 * @brief How fast people are. Retail has it by the class of the model (0x14110AC40). All 58 models of the table of people turn alike, half a
 * circle a second (measured). How fast they walk is in their motions; these numbers only say how long a script waits for them. So ours
 * goes by the name: most have a letter for their age behind the one for where they live.
 */
static RunnerSpeeds GetSpeedsOfPeople(std::string_view Model) noexcept
{
    static constexpr float kTurn = std::numbers::pi_v<float>;
    static constexpr float kSideTurn = 0.17453293f;
    static constexpr RunnerSpeeds kOthers = { 1.16f, 5.2f, kTurn, kSideTurn };
    static constexpr RunnerSpeeds kChildren = { 1.04f, 3.32f, kTurn, kSideTurn };
    static constexpr RunnerSpeeds kOld = { 0.75f, 1.76f, kTurn, kSideTurn };
    static constexpr size_t kAge = 1;
    static constexpr size_t kShortNames = 6; // three letters and a number

    if (Model.starts_with("yonah") || Model.starts_with("YONAH"))
    {
        return kChildren;
    }

    const int Age = Model.size() == kShortNames ? tolower(static_cast<unsigned char>(Model[kAge])) : 0;

    return Age == 'c' ? kChildren : Age == 'o' ? kOld : kOthers;
}

/** @brief What it is worth here. 0x140420050 (read), which 0x1404264A0 gives it. */
static EnemyParam FindNumbers(const ActorKind& Kind, int32_t Number)
{
    static constexpr int32_t kLateFlag = 918; // of the story: then the difficulty has other factors

    const CScriptMan& Scripts = CScriptMan::GetInstance();
    const ScriptTable& Map = Scripts.GetTable(CScriptMan::Table_Map);
    EnemyParam Base = {};

    if (!EnemyTables::FindBase(Scripts.GetGameTable(), Kind.m_Model, Base))
    {
        capgras::Log("no numbers say what %s is worth", std::string(Kind.m_Model).c_str());
    }

    const bool IsLate = GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Game, kLateFlag);

    return EnemyTables::Make(Base, Map, EnemyTables::FindRow(Map, Number), snow::GameDifficult::GetInstance().Get(), IsLate);
}

/** @brief Its numbers and habits. 0x1402A3F70 (read). @param FillUp also makes its life full, and takes the level */
static void SetNumbers(CActorVehicle& Enemy, const ActorKind& Kind, int32_t Number, bool FillUp)
{
    const EnemyParam Numbers = FindNumbers(Kind, Number);
    Enemy.GetNumbers().Set(Numbers, FillUp);

    // The last digit of the model's name. 0x140199440 (read).
    const int32_t Variant = isdigit(static_cast<unsigned char>(Kind.m_Model.back())) != 0 ? Kind.m_Model.back() - '0' : 0;
    Enemy.SetHabits({ Numbers.m_SightDistance_maybe, Numbers.m_SightAngle_maybe, Numbers.m_Eagerness, Numbers.m_AttackWish,
                      Numbers.m_FarAttackWish, Numbers.m_EvadeChance, Numbers.m_BlowsToFall, Numbers.m_Unknown20[0], Numbers.m_DropItem_maybe,
                      { Numbers.m_LaterMarks[0], Numbers.m_LaterMarks[1] },
                      { Numbers.m_LifeShares[0], Numbers.m_LifeShares[1], Numbers.m_LifeShares[2] } },
                    Variant);
}

/** @brief With its numbers it begins to live. */
static void BeginEnemy(CActorVehicle& Enemy, const ActorKind& Kind, int32_t Number)
{
    SetNumbers(Enemy, Kind, Number, true);
    Enemy.SetParameters(&Enemy.GetNumbers());
    Enemy.GetRunner().SetSpeeds(Kind.m_Speeds);
    Enemy.Begin();
    capgras::Log("%s, enemy %d: level %d, life %d", std::string(Kind.m_Model).c_str(), Number, Enemy.GetNumbers().GetLevel(),
                 Enemy.GetNumbers().GetLife());
}

void ScriptActors::ChangeNumbers(int32_t Id, int32_t Number)
{
    static constexpr int32_t kNumbersChanged = 0x42;

    if (EnemyTables::FindRow(CScriptMan::GetInstance().GetTable(CScriptMan::Table_Map), Number) < 0)
    {
        return;
    }

    for (const Placed& Somebody : m_Placed)
    {
        auto* const pEnemy = Somebody.m_Id == Id ? dynamic_cast<CActorVehicle*>(CActor::Find(Somebody.m_Actor)) : nullptr;
        const ActorKind* const pKind = pEnemy != nullptr ? FindActorKind(pEnemy->GetModelName()) : nullptr;

        if (pKind != nullptr)
        {
            SetNumbers(*pEnemy, *pKind, Number, false);
            pEnemy->HandleMessage({ kNumbersChanged });
        }
    }
}

CActorModelBase* ScriptActors::Put(Kind What, int32_t Number, int32_t Id, const tp::K_MATH::CMatrix& Place)
{
    const bool IsPerson = What == Kind::Unique;
    const Entry Somebody = FindEntry(What, Number);

    // Of the other animals only the eagle has a class here; the cat's needs numbers that only the sheet of enemies has.
    const ActorKind* const pKnown = IsPerson ? nullptr : FindActorKind(Somebody.m_Name);
    const bool IsEagle = pKnown != nullptr && pKnown->m_Class == ActorMan::ClassNumber::Eagle;
    const ActorKind* const pKind = What == Kind::Enemy || IsEagle ? pKnown : nullptr;
    const ActorMan::ClassNumber Class = IsPerson           ? ActorMan::ClassNumber::HumanNpc
                                        : pKind != nullptr ? pKind->m_Class
                                                           : ActorMan::ClassNumber::Event;

    // Retail asks the actor whether it can fly (106). Most animals have no class here, so all of their sheet is left out.
    CActorModelBase* const pActor = Make(Somebody.m_Name, Class, What == Kind::Common ? Place : FindNearestFloor(Place));

    if (pActor == nullptr)
    {
        return nullptr;
    }

    if (!IsPerson && pKind == nullptr)
    {
        capgras::NotBuilt(0x14014AE40, "what animals and most enemies do by themselves: here they only stand");
        pActor->SetKind(CActor::Kind_Default); // these are no things, only their classes are not built
    }

    const int32_t Standing = PlayStanding(*pActor, Somebody.m_Motion);

    // Ours for animals: who stands on the ground would fall the last bit by themselves, and birds would not.
    static constexpr float kAnimalDepth = 3.0f;
    static constexpr float kAnimalAbove = 1.0f;
    static constexpr float kDepth = 0.1f;  // 0x14041ED60
    static constexpr float kAbove = 0.05f; // 0x140ABE628
    const bool IsAnimal = What == Kind::Common;

    if (!IsEagle)
    {
        pActor->PutOnFloor(IsAnimal ? kAnimalDepth : kDepth, false, IsAnimal ? kAnimalAbove : kAbove);
    }

    Add(*pActor, Id, IsPerson ? Number : kNone);

    if (IsPerson)
    {
        auto& Person = static_cast<CActorHumanNpc&>(*pActor);
        Person.SetTalkDistance(Somebody.m_TalkDistance);
        Person.SetStanding(Standing);
        Person.SetTalking(Person.GetMotion().IsCreated() && !Somebody.m_TalkMotion.empty() ? Person.GetMotion().Find(Somebody.m_TalkMotion)
                                                                                           : tp::mot::MotionPackages::kNoMotion);
        Person.SetTurnsToTalk(Somebody.m_bTurnsToTalk);
        Person.SetViews(Somebody.m_InnerView, Somebody.m_OuterView);
        Person.GetRunner().SetSpeeds(GetSpeedsOfPeople(Somebody.m_Name));
        Person.ChooseParts(Somebody.m_Name, Somebody.m_Parts);

        LifePlan Plan = Somebody.m_Plan;
        const tp::K_MATH::CVector Ahead = Place.GetColumn(tp::K_MATH::kForwardColumn);
        Plan.m_Yaw = std::atan2(Ahead.m_X, Ahead.m_Z);
        Plan.m_Home = pActor->GetPosition();
        Person.Live(Plan);

        const tp::K_MATH::CVector Position = pActor->GetPosition();
        capgras::Log("%s, number %d, is at (%.2f %.2f %.2f)", std::string(Somebody.m_Name).c_str(), Number, Position.m_X, Position.m_Y,
                     Position.m_Z);
    }

    if (IsEagle)
    {
        auto& Eagle = static_cast<CActorEagle&>(*pActor);
        Eagle.GetRunner().SetSpeeds(pKind->m_Speeds);
        Eagle.Begin();
    }
    else if (pKind != nullptr && !pKind->m_Motions.empty())
    {
        const EnemyParam Numbers = FindNumbers(*pKind, Number);
        auto& Animal = static_cast<CActorHasScript&>(*pActor);
        Animal.SetNumbers(Numbers);
        Animal.SetMotionNames(pKind->m_Motions);

        std::string Program(pKind->GetProgram());
        std::transform(Program.begin(), Program.end(), Program.begin(),
                       [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
        Animal.OpenScript(FindModel(Somebody.m_Name)->m_Program, Program);
    }
    else if (pKind != nullptr)
    {
        BeginEnemy(static_cast<CActorVehicle&>(*pActor), *pKind, Number);
    }

    return pActor;
}

void ScriptActors::PutGroup(int32_t Group, bool Fades, float Seconds)
{
    const CScriptMan& Scripts = CScriptMan::GetInstance();
    const ScriptTable& Map = Scripts.GetTable(CScriptMan::Table_Map);

    for (const EnemyPlace& Somebody : EnemyGroups::Spread(EnemyGroups::Find(Map, Scripts.GetGameTable(), Group)))
    {
        CActorModelBase* const pEnemy = Put(Kind::Enemy, Somebody.m_Enemy, Group, Somebody.m_Place);

        if (auto* const pFighter = dynamic_cast<CActorVehicle*>(pEnemy))
        {
            pFighter->SetMoveArea(Somebody.m_MoveArea);
            pFighter->ComeForth(Seconds * Somebody.m_Turn, Fades);
        }
        else if (auto* const pAnimal = dynamic_cast<CActorHasScript*>(pEnemy))
        {
            pAnimal->SetMoveArea(Somebody.m_MoveArea);
        }

        if (pEnemy != nullptr)
        {
            const tp::K_MATH::CVector Position = pEnemy->GetPosition();
            capgras::Log("enemy %d of group %d is at (%.2f %.2f %.2f)", Somebody.m_Enemy, Group, Position.m_X, Position.m_Y, Position.m_Z);
        }
    }
}

CActorModelBase* ScriptActors::PutThing(std::string_view Name, int32_t Id, const tp::K_MATH::CMatrix& Place)
{
    CActorModelBase* const pActor = Make(Name, ActorMan::ClassNumber::Event, Place);

    if (pActor != nullptr)
    {
        PlayStanding(*pActor, {});
        Add(*pActor, Id);
    }

    return pActor;
}

bool ScriptActors::PlayMotion(int32_t Number, std::string_view Motion, int32_t Count, const char* pFunction)
{
    CActorHumanNpc* const pPerson = FindPerson(Number);

    if (pPerson == nullptr || !pPerson->GetMotion().IsCreated())
    {
        return false;
    }

    const int32_t Named = pPerson->GetMotion().Find(Motion);

    if (Named == tp::mot::MotionPackages::kNoMotion)
    {
        capgras::Log("number %d has no motion %s", Number, std::string(Motion).c_str());
    }

    snow::ScriptAction Action = { .m_Kind = snow::ScriptAction::Kind::PlayMotion, .m_Count = Count, .m_Motion = std::string(Motion) };

    if (pFunction != nullptr && *pFunction != '\0')
    {
        Action.m_OnDone = [Name = std::string(pFunction)](void) { ScriptCallbacks::GetInstance().Request(Name.c_str()); };
    }

    pPerson->DoForScript(Action);

    return true;
}

void ScriptActors::PlayThingMotion(int32_t Id, std::string_view Motion, bool Loops)
{
    static constexpr float kBlendSeconds = 0.2f; // 0x140ABEBE4

    for (size_t Index = 0; CActor* const pActor = Find(Id, Index); ++Index)
    {
        auto& Thing = static_cast<CActorModelBase&>(*pActor); // Make has no others
        const int32_t Named = Thing.GetMotion().IsCreated() ? Thing.GetMotion().Find(Motion) : tp::mot::MotionPackages::kNoMotion;

        if (Named != tp::mot::MotionPackages::kNoMotion)
        {
            tp::mot::MotionOrder Order;
            Order.m_Motion = Named;
            Order.m_bLoops = Loops;
            Order.m_BlendTime = kBlendSeconds;
            Thing.Play(0, Order);
        }
    }
}

void ScriptActors::Add(const CActor& Actor, int32_t Id, int32_t Unique)
{
    m_Placed.push_back({ Actor.GetHandle(), Unique, Id });
}

void ScriptActors::SetId(const CActor& Actor, int32_t Id)
{
    const auto Known = std::find_if(m_Placed.begin(), m_Placed.end(),
                                    [&Actor](const Placed& Somebody) { return Somebody.m_Actor == Actor.GetHandle(); });

    if (Known != m_Placed.end())
    {
        Known->m_Id = Id;
    }
    else
    {
        Add(Actor, Id);
    }
}

CActor* ScriptActors::FindUnique(int32_t Number) const noexcept
{
    if (Number == kPlayer)
    {
        return snow::PlayableManager::GetInstance().GetPlayer();
    }

    if (CActorPartner* const pPartner = FindPartner(Number))
    {
        return pPartner;
    }

    for (const Placed& Somebody : m_Placed)
    {
        if (Somebody.m_Unique == Number && Number != kNone)
        {
            if (CActor* const pActor = CActor::Find(Somebody.m_Actor))
            {
                return pActor;
            }
        }
    }

    return nullptr;
}

CActorPartner* ScriptActors::FindPartner(int32_t Number) const noexcept
{
    return CompanionMan::GetInstance().Find(static_cast<CompanionMan::Who>(Number));
}

CActorHumanNpc* ScriptActors::FindPerson(int32_t Number) const noexcept
{
    return dynamic_cast<CActorHumanNpc*>(FindUnique(Number));
}

CActor* ScriptActors::Find(int32_t Id, size_t Index) const noexcept
{
    for (const Placed& Somebody : m_Placed)
    {
        CActor* const pActor = Somebody.m_Id == Id && Id != kNone ? CActor::Find(Somebody.m_Actor) : nullptr;

        if (pActor != nullptr && Index-- == 0)
        {
            return pActor;
        }
    }

    // Who goes along with the player was not put there by a script, but has a number as well.
    CActor* const pKaine = Id == kIdOfKaine && Index == 0 ? CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine) : nullptr;

    return pKaine != nullptr && pKaine->IsActive() ? pKaine : nullptr;
}

int32_t ScriptActors::GetId(const CActor& Actor) const noexcept
{
    if (&Actor == CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine))
    {
        return kIdOfKaine;
    }

    const auto Found = std::find_if(m_Placed.begin(), m_Placed.end(),
                                    [&Actor](const Placed& Somebody) { return CActor::Find(Somebody.m_Actor) == &Actor; });

    return Found != m_Placed.end() ? Found->m_Id : kNone;
}

int32_t ScriptActors::Count(int32_t Id) const noexcept
{
    return static_cast<int32_t>(std::count_if(m_Placed.begin(), m_Placed.end(),
                                              [Id](const Placed& Somebody)
                                              {
                                                  const CActor* const pActor =
                                                      Somebody.m_Id == Id && Id != kNone ? CActor::Find(Somebody.m_Actor) : nullptr;

                                                  return pActor != nullptr && !pActor->IsDead();
                                              }));
}

void ScriptActors::Forget(const CActor& Actor) noexcept
{
    for (Placed& Somebody : m_Placed)
    {
        if (CActor::Find(Somebody.m_Actor) == &Actor)
        {
            Somebody.m_Id = kNone;
        }
    }
}

void ScriptActors::Remove(int32_t Id)
{
    while (CActor* const pActor = Find(Id))
    {
        std::erase_if(m_Placed, [pActor](const Placed& Somebody) { return CActor::Find(Somebody.m_Actor) == pActor; });
        ActorMan::GetInstance().Remove(*pActor);
    }
}

void ScriptActors::Clear(void) noexcept
{
    m_Placed.clear();
    m_Models.clear();
}
