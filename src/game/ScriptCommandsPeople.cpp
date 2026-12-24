#include "game/ScriptCommands.h"

#include <cmath>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorRanges.h"
#include "game/ActorWhiteBook.h"
#include "game/CActorDoor.h"
#include "game/CActorDamageDummy.h"
#include "game/CActorHasScript.h"
#include "game/CActorHumanNpc.h"
#include "game/ActorPlayable.h"
#include "game/CActorModelBase.h"
#include "game/CActorPartner.h"
#include "game/CompanionMan.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptPathScenes.h"
#include "game/ScriptScenes.h"
#include "game/StateActionOpenDoor.h"
#include "libtp/effect_lib/CEffect.h"

/** @brief Commands about the people, animals, enemies, things and doors of a map. */

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using Kind = ScriptActors::Kind;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr int kForwardColumn = 2;

/** @brief Four arguments from First on: the place, and degrees to the left. */
static CMatrix GetPlace(const ScriptCall& Call, size_t First) noexcept
{
    CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(First + 3) * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(First), Call.GetFloat(First + 1), Call.GetFloat(First + 2) });

    return Place;
}

/** @brief Whom the first argument means: a person by their own number, or the first with a number of the script's. */
template <bool IsUnique>
static CActor* FindActor(const ScriptCall& Call) noexcept
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    return IsUnique ? Actors.FindUnique(Call.GetInt(0)) : Actors.Find(Call.GetInt(0));
}

/** @brief 0x1406EDE30 and 0x1406EDE60 (read). They count while the map loads. */
static void LoadModel(ScriptCall& Call)
{
    ScriptActors::GetInstance().LoadModel(Call.GetText(0));
}

static void LoadModelsOfTable(ScriptCall&)
{
    ScriptActors::GetInstance().LoadModelsOfTable();
}

/** @brief Who, the script's number for them, and where. 0x1406F10F0, 0x1406F0810 and 0x1406F0110 (read). */
template <Kind What>
static void PutAtPlace(ScriptCall& Call)
{
    ScriptActors::GetInstance().Put(What, Call.GetInt(0), Call.GetInt(1), GetPlace(Call, 2));
}

/** @brief The same at a point of the map's table. */
template <Kind What>
static void PutAtPoint(ScriptCall& Call)
{
    if (CMatrix Place; CScriptMan::GetInstance().FindPoint(Call.GetInt(2), Place))
    {
        ScriptActors::GetInstance().Put(What, Call.GetInt(0), Call.GetInt(1), Place);
    }
}

/** @brief At a place out of the map's file of places. 0x1406EFF50 (read). Not built: the last argument lets them take shape slowly. */
static void PutEnemyAtScenePoint(ScriptCall& Call)
{
    if (const std::optional<CMatrix> Place = ScriptScenes::GetInstance().FindPoint(Call.GetInt(2)))
    {
        ScriptActors::GetInstance().Put(Kind::Enemy, Call.GetInt(0), Call.GetInt(1), *Place);
    }
}

/**
 * @brief At a place, turned about all three axes, in degrees. 0x1406F03B0 (read, but for the order of the turns, which is inferred). Not built: whether they take shape slowly,
 * and whether they look for the floor.
 */
static void PutEnemyTurned(ScriptCall& Call)
{
    CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(6) * kRadiansPerDegree);
    Place = Place * tp::K_MATH::MakeRotationX(Call.GetFloat(5) * kRadiansPerDegree) *
            tp::K_MATH::MakeRotationZ(Call.GetFloat(7) * kRadiansPerDegree);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(2), Call.GetFloat(3), Call.GetFloat(4) });
    ScriptActors::GetInstance().Put(Kind::Enemy, Call.GetInt(0), Call.GetInt(1), Place);
}

/** @brief How many enemies are so near to the player, over all three axes. 0x1406EB410 (read). */
static void CountEnemiesNearPlayer(ScriptCall& Call)
{
    const CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    int32_t Count = 0;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        const bool Counts = pPlayer != nullptr && (Actor->GetKind() & CActor::Kind_Enemy) != 0 && Actor->IsAlive();
        Count += Counts && tp::K_MATH::GetLength(Actor->GetPosition() - pPlayer->GetPosition()) <= Call.GetFloat(0) ? 1 : 0;
    }

    Call.Answer(Count);
}

/** @brief A motion on one of the channels of a model, on top of what it does: a face with its eyes closed, for one. */
static void PlayOnChannel(CActor* pActor, int32_t Channel, const char* pMotion, float BlendSeconds, bool Loops, float Speed, float Frame)
{
    auto* const pModel = dynamic_cast<CActorModelBase*>(pActor);
    const int32_t Named = pModel != nullptr && pModel->GetMotion().IsCreated() ? pModel->GetMotion().Find(pMotion)
                                                                               : tp::mot::MotionPackages::kNoMotion;

    if (Named == tp::mot::MotionPackages::kNoMotion)
    {
        return;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Named;
    Order.m_bLoops = Loops;
    Order.m_Start = tp::mot::MotionOrder::Start::GoOn;
    Order.m_BlendTime = BlendSeconds;
    Order.m_Speed = Speed;
    Order.m_Frame = Frame;
    pModel->Play(Channel, Order);
}

/** @brief The motion, its channel, seconds to get there, whether it repeats, how fast, and where it begins. 0x1406F54C0, 0x140705750 (read). */
template <bool IsUnique>
static void SetMotionOnChannel(ScriptCall& Call)
{
    PlayOnChannel(FindActor<IsUnique>(Call), Call.GetInt(2), Call.GetText(1), Call.GetFloat(3), Call.GetInt(4) != 0, Call.GetFloat(5),
                  Call.GetFloat(6));
}

static constexpr float kUsualBlendSeconds = 0.2f; // 0x140ABEBE4

/**
 * @brief The whole body at once, whatever it does. 0x140703240 (read). Not built: after a motion that does not repeat, retail goes back to the
 * one before.
 */
static void SetUniqueMotion(ScriptCall& Call)
{
    PlayOnChannel(FindActor<true>(Call), 0, Call.GetText(1), kUsualBlendSeconds, Call.GetInt(2) != 0, 1.0f, 0.0f);
}

/** @brief For somebody of a scene of the map. 0x1406F8DF0 (read). */
static void SetSceneActorMotion(ScriptCall& Call)
{
    PlayOnChannel(ScriptScenes::GetInstance().Find(Call.GetInt(0)), 0, Call.GetText(1), kUsualBlendSeconds, Call.GetInt(2) != 0, 1.0f, 0.0f);
}

/** @brief Where the first effect of a group is, and its angle about y in degrees; the zero point without one. 0x1406EAAC0 (read). */
static void GetEffectPlace(ScriptCall& Call)
{
    const tp::effect_lib::CEffect* const pEffect = ScriptScenes::GetInstance().FindEffect(Call.GetInt(0), 0);
    const CMatrix Place = pEffect != nullptr ? pEffect->GetTransform() : CMatrix();
    const CVector Position = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Forward = Place.GetColumn(tp::K_MATH::kForwardColumn);

    Call.Answer(Position.m_X);
    Call.m_Answers.Add(Position.m_Y);
    Call.m_Answers.Add(Position.m_Z);
    Call.m_Answers.Add(std::atan2(Forward.m_X, Forward.m_Z) / kRadiansPerDegree);
}

/** @brief Whether the book that flies along is there, and a point as it sees it, in the world. 0x1406ECA40 (read). */
static void GetBookPlace(ScriptCall& Call)
{
    const snow::ActorWhiteBook* const pBook = snow::PlayableManager::GetInstance().GetBook();
    const bool IsThere = pBook != nullptr && pBook->IsActive();
    const CVector Point = IsThere ? tp::K_MATH::Transform(pBook->GetMatrix(), { Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) }) : CVector();

    Call.Answer(IsThere ? 1 : 0);
    Call.m_Answers.Add(Point.m_X);
    Call.m_Answers.Add(Point.m_Y);
    Call.m_Answers.Add(Point.m_Z);
}

/** @brief A group of the map's table. 0x1406EFE80 (read): its second argument lets them take shape little by little. */
static void PutEnemyGroup(ScriptCall& Call)
{
    ScriptActors::GetInstance().PutGroup(Call.GetInt(0), Call.GetInt(1) != 0, 0.0f);
}

/** @brief The same one after the other, within so many seconds. 0x1406EFED0 (read). */
static void PutEnemyGroupSlowly(ScriptCall& Call)
{
    ScriptActors::GetInstance().PutGroup(Call.GetInt(0), Call.GetInt(1) != 0, Call.GetFloat(2));
}

/** @brief 0x1406E55D0 (read). */
static void ChangeEnemyNumbers(ScriptCall& Call) { ScriptActors::GetInstance().ChangeNumbers(Call.GetInt(0), Call.GetInt(1)); }

/** @brief Something to strike that nobody sees: number, size, the function that hears of it, and where. 0x1406EFC90 (read). */
static void PutDamageDummy(ScriptCall& Call)
{
    tp::K_MATH::CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(5) });

    CActor* const pMade = ActorMan::GetInstance().Create(ActorMan::ClassNumber::DamageDummy, Place);

    if (auto* const pDummy = dynamic_cast<CActorDamageDummy*>(pMade))
    {
        pDummy->SetUp(Call.GetFloat(1), Call.GetText(2));
        ScriptActors::GetInstance().Add(*pDummy, Call.GetInt(0));
    }
}

/** @brief Somebody's edges light up, by a name of the game's list, or stop. 0x1406EF5F0 and 0x14070B8C0 (read). */
static void PlayRimFlash(ScriptCall& Call)
{
    if (auto* const pModel = dynamic_cast<CActorModelBase*>(FindActor<true>(Call)))
    {
        pModel->PlayRimFlash(Call.GetText(1), snow::ModelRimFlashes::kScript);
    }
}

static void StopRimFlash(ScriptCall& Call)
{
    if (auto* const pModel = dynamic_cast<CActorModelBase*>(FindActor<true>(Call)))
    {
        pModel->GetRimFlashes().Stop(snow::ModelRimFlashes::kScript, false);
    }
}

/** @brief 0x1406E9C30 (read). */
static void GetActorCount(ScriptCall& Call)
{
    Call.Answer(ScriptActors::GetInstance().Count(Call.GetInt(0)));
}

/** @brief How many with this number are in one of the places that the scripts watch. 0x1406EA150 (read). */
static void CountActorsInArea(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();
    int32_t Inside = 0;

    for (size_t Index = 0; const CActor* const pActor = Actors.Find(Call.GetInt(0), Index); ++Index)
    {
        const CVector Position = pActor->GetPosition();
        Inside += ScriptCallbacks::GetInstance().IsInArea(Call.GetInt(1), Position, Position) ? 1 : 0;
    }

    Call.Answer(Inside);
}

/** @brief Whether a person, or the player, is in such a place. 0x1406ED2F0 (read). */
static void IsPersonInArea(ScriptCall& Call)
{
    const CActor* const pActor = FindActor<true>(Call);
    const CVector Position = pActor != nullptr ? pActor->GetPosition() : CVector();

    Call.Answer(pActor != nullptr && ScriptCallbacks::GetInstance().IsInArea(Call.GetInt(1), Position, Position) ? 1 : 0);
}

/** @brief A thing by its model, the script's number for it, and where. 0x1406F0DD0 and 0x1406F0D10 (read). */
static void PutThingAtPlace(ScriptCall& Call)
{
    ScriptActors::GetInstance().PutThing(Call.GetText(0), Call.GetInt(1), GetPlace(Call, 2));
}

static void PutThingAtPoint(ScriptCall& Call)
{
    if (CMatrix Place; CScriptMan::GetInstance().FindPoint(Call.GetInt(2), Place))
    {
        ScriptActors::GetInstance().PutThing(Call.GetText(0), Call.GetInt(1), Place);
    }
}

/** @brief All with this number. 0x1406F13F0 (read), which leaves the negative ones alone. */
static void RemoveActors(ScriptCall& Call)
{
    if (Call.GetInt(0) >= 0)
    {
        ScriptActors::GetInstance().Remove(Call.GetInt(0));
    }
}

/** @brief From one number to another, both included. 0x1406F1470 (read). */
static void RemoveActorRange(ScriptCall& Call)
{
    for (int32_t Id = Call.GetInt(0); Id <= Call.GetInt(1); ++Id)
    {
        if (Id >= 0)
        {
            ScriptActors::GetInstance().Remove(Id);
        }
    }
}

/** @brief One of the three numbers of their place, 0 if they are not there. 0x1406EC630, 0x1406EA2B0 (read) and those like them. */
template <bool IsUnique, float CVector::*Axis>
static void GetPosition(ScriptCall& Call)
{
    const CActor* const pActor = FindActor<IsUnique>(Call);

    Call.Answer(pActor != nullptr ? pActor->GetPosition().*Axis : 0.0f);
}

/** @brief Which way they look, in degrees to the left. 0x1406EC7A0 (read). */
template <bool IsUnique>
static void GetRotationY(ScriptCall& Call)
{
    const CActor* const pActor = FindActor<IsUnique>(Call);
    const CVector Forwards = pActor != nullptr ? pActor->GetMatrix().GetColumn(kForwardColumn) : CVector{ 0.0f, 0.0f, 1.0f };

    Call.Answer(atan2f(Forwards.m_X, Forwards.m_Z) / kRadiansPerDegree);
}

/** @brief A person who is somewhere else looks another way at home, too. */
static void PlaceSomebody(CActor& Who, const CMatrix& Place)
{
    Who.PlaceAt(Place, false);

    if (auto* const pPerson = dynamic_cast<CActorHumanNpc*>(&Who))
    {
        const CVector Ahead = Place.GetColumn(kForwardColumn);
        pPerson->SetHomeYaw(atan2f(Ahead.m_X, Ahead.m_Z));
    }
}

/** @brief To a place as high as the script says, not down to the floor. 0x1407039C0 (read). */
static void SetPosition(ScriptCall& Call)
{
    if (CActor* const pActor = FindActor<true>(Call))
    {
        PlaceSomebody(*pActor, GetPlace(Call, 1));
    }
}

/** @brief The same with a point. 0x140703C70 (read). */
static void SetPositionToPoint(ScriptCall& Call)
{
    CActor* const pActor = FindActor<true>(Call);
    CMatrix Place;

    if (pActor != nullptr && CScriptMan::GetInstance().FindPoint(Call.GetInt(1), Place))
    {
        PlaceSomebody(*pActor, Place);
    }
}

// ---- a script leads an animal or an enemy: always the first one with that number ----------------------------------------

/** @brief 0x1407073E0 and 0x1406E8840 (read), and for all with the number 0x1407074B0 and 0x1406E8910 (read). */
template <bool IsOn, bool IsForAll>
static void SetActorScriptMode(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    for (size_t Index = 0; CActor* const pActor = Actors.Find(Call.GetInt(0), Index); ++Index)
    {
        if (auto* const pWho = dynamic_cast<CActorVehicle*>(pActor))
        {
            pWho->SetScriptMode(IsOn);
        }
        else if (auto* const pAnimal = dynamic_cast<CActorHasScript*>(pActor))
        {
            pAnimal->DoForScript({ .m_Kind = IsOn ? snow::ScriptAction::Kind::Stand : snow::ScriptAction::Kind::None });
        }

        if (!IsForAll)
        {
            break;
        }
    }
}

/** @brief Whoever has no states yet is done at once, which is ours; retail leads those with programs of their own another way. */
static void Lead(ScriptCall& Call, const snow::ScriptAction& Action)
{
    CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0));

    if (auto* const pWho = dynamic_cast<CActorVehicle*>(pActor))
    {
        pWho->DoForScript(Action);
    }
    else if (auto* const pAnimal = dynamic_cast<CActorHasScript*>(pActor))
    {
        pAnimal->DoForScript(Action);
    }
    else if (pActor != nullptr && Action.m_OnDone)
    {
        capgras::NotBuilt(0x140114980, "how a script leads animals and bosses: they are done at once");
        Action.m_OnDone();
    }
}

/** @brief 0x1406F6660 (read). */
static void LetActorStay(ScriptCall& Call) { Lead(Call, { .m_Kind = snow::ScriptAction::Kind::Stand }); }

/** @brief 0x1406F5C70 (read). */
static void LetActorSeek(ScriptCall& Call)
{
    Lead(Call, { .m_Kind = snow::ScriptAction::Kind::Seek,
                 .m_bRuns = Call.GetInt(4) != 0,
                 .m_Goal = { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) },
                 .m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(5)) });
}

/** @brief 0x1406F5F60 (read). */
static void LetActorSeekWithSpeed(ScriptCall& Call)
{
    snow::ScriptAction Action = { .m_Kind = snow::ScriptAction::Kind::Seek, .m_bRuns = Call.GetInt(4) != 0 };
    Action.m_Goal = { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) };
    Action.m_SpeedRate = Call.GetFloat(5);
    Action.m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(6));
    Lead(Call, Action);
}

/** @brief To a place on the ground. 0x1406F59C0 (read). */
static void LetActorLook(ScriptCall& Call)
{
    const CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0));
    const CVector From = pActor != nullptr ? pActor->GetPosition() : CVector();
    const float Yaw = atan2f(Call.GetFloat(1) - From.m_X, Call.GetFloat(2) - From.m_Z);

    Lead(Call, { .m_Kind = snow::ScriptAction::Kind::Look, .m_Yaw = Yaw, .m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(3)) });
}

/** @brief To an angle in the world, in degrees. 0x1406F6750 (read). */
static void LetActorTurn(ScriptCall& Call)
{
    Lead(Call, { .m_Kind = snow::ScriptAction::Kind::Look,
                 .m_Yaw = Call.GetFloat(1) * kRadiansPerDegree,
                 .m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(2)) });
}

/** @brief Its name, how often, and a function. 0x1406F6260 (read). */
static void LetActorPlayMotion(ScriptCall& Call)
{
    snow::ScriptAction Action = { .m_Kind = snow::ScriptAction::Kind::PlayMotion, .m_Count = Call.GetInt(2), .m_Motion = Call.GetText(1) };
    Action.m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(3));
    Lead(Call, Action);
}

/** @brief 0x1406EDFC0 (read). */
static void LoadPathScene(ScriptCall& Call) { ScriptPathScenes::GetInstance().Want(Call.GetInt(0)); }

/** @brief 0x140709920 (read). The third value says which of eight lists it goes into; one is enough here. */
static void StartPathScene(ScriptCall& Call)
{
    ScriptPathScenes::GetInstance().Start({ .m_File = Call.GetInt(0),
                                            .m_Scene = Call.GetInt(1),
                                            .m_OnDone = ScriptCallbacks::MakeRequest(Call.GetText(3)),
                                            .m_SecondsBeforeEnd = Call.GetFloat(4),
                                            .m_BlendIn = Call.GetFloat(5),
                                            .m_BlendOut = Call.GetFloat(6),
                                            .m_bLoops = Call.GetInt(7) != 0 });
}

/** @brief 0x1407008A0 (read). */
static void SetPlayerVisible(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        pPlayer->SetShown(Call.GetInt(0) != 0);
    }
}

/** @brief The area that all with this number do not leave, or below 0 for none. 0x1406F5620 (read). */
static void SetActorsArea(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    for (size_t Index = 0; CActor* const pActor = Actors.Find(Call.GetInt(0), Index); ++Index)
    {
        if (auto* const pWho = dynamic_cast<CActorVehicle*>(pActor))
        {
            pWho->SetMoveArea(Call.GetInt(1));
        }
    }
}

/** @brief Whom, the number of the message, and its value. 0x1406F3D00 (read). */
static void SendMessageToPerson(ScriptCall& Call)
{
    if (CActor* const pActor = FindActor<true>(Call))
    {
        pActor->HandleScriptMessage(Call.GetInt(1), Call.GetInt(2));
    }
}

/** @brief The same to all with this number. 0x1406F3C80 (read). */
static void SendMessageToActors(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    for (size_t Index = 0; CActor* const pActor = Actors.Find(Call.GetInt(0), Index); ++Index)
    {
        pActor->HandleScriptMessage(Call.GetInt(1), Call.GetInt(2));
    }
}

/**
 * @brief Whose way to whom counts, then twice a distance and a function: the one for coming near, the one for going away. 0x1406E3DF0, and
 * for the first actor with a script's number 0x1406E3F00 (read).
 */
template <bool IsPerson>
static void AddActorRangeCallback(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();
    const CActor* const pWhose = IsPerson ? Actors.FindUnique(Call.GetInt(0)) : Actors.Find(Call.GetInt(0));
    const CActor* const pOther = Actors.FindUnique(Call.GetInt(1));

    if (pWhose != nullptr && pOther != nullptr)
    {
        ActorRanges::GetInstance().Add(*pWhose, *pOther,
                                       { { { Call.GetFloat(2), Call.GetText(3) }, { Call.GetFloat(4), Call.GetText(5) } } });
    }
}

/** @brief 0x1406F1530 and 0x1406F1570 (read). */
template <bool IsPerson>
static void RemoveActorRangeCallback(ScriptCall& Call)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    if (const CActor* const pWhose = IsPerson ? Actors.FindUnique(Call.GetInt(0)) : Actors.Find(Call.GetInt(0)))
    {
        ActorRanges::GetInstance().Remove(*pWhose);
    }
}

/** @brief All with this number, to one place. 0x1406F56E0 (read). */
static void SetActorsPosition(ScriptCall& Call)
{
    ScriptActors& Actors = ScriptActors::GetInstance();

    for (size_t Index = 0; CActor* const pActor = Actors.Find(Call.GetInt(0), Index); ++Index)
    {
        pActor->PlaceAt(GetPlace(Call, 1), false);
    }
}

/** @brief A motion for all with this number, for good or once. 0x1406FE0D0 (read). */
static void SetActorsMotion(ScriptCall& Call)
{
    ScriptActors::GetInstance().PlayThingMotion(Call.GetInt(0), Call.GetText(1), Call.GetInt(2) != 0);
}

/** @brief Whether they are there for the player: 0x1406E3AA0 and 0x1406E8770 (read), but for some kinds that do more then. */
template <bool IsActive>
static void SetActive(ScriptCall& Call)
{
    CompanionMan::GetInstance().SetPresent(static_cast<CompanionMan::Who>(Call.GetInt(0)), IsActive);

    if (ScriptActors::GetInstance().FindPartner(Call.GetInt(0)) != nullptr)
    {
        return;
    }

    if (CActor* const pActor = FindActor<true>(Call))
    {
        pActor->SetActive(IsActive);
        pActor->SetShown(IsActive);
    }
}

// ---- the scenes of a map, with its doors ------------------------------------------------------------------------------------------------

/** @brief 0x1406EDED0 (read). */
static void LoadScene(ScriptCall& Call)
{
    ScriptScenes::GetInstance().Load(Call.GetInt(0));
}

/** @brief Which one, in which group, and what of it. 0x1406F8D70 (read). */
static void SetScene(ScriptCall& Call)
{
    ScriptScenes::GetInstance().Set(Call.GetInt(0), Call.GetInt(1), static_cast<ScriptScenes::Kind>(Call.GetInt(2)));
}

/** @brief A block by its number: 0 and it can be used, 1 and it cannot. 0x1406E5EC0 (read). */
static void ControlBox(ScriptCall& Call)
{
    static constexpr int32_t kFirstMessage = 52;

    CActor* const pBox = ScriptScenes::GetInstance().Find(Call.GetInt(0));

    if (const int32_t What = Call.GetInt(1); pBox != nullptr && (What == 0 || What == 1))
    {
        pBox->HandleMessage({ kFirstMessage + What, nullptr, Call.GetInt(2), Call.GetInt(3) });
    }
}

/** @brief The same for a file of places. 0x1406EDE70 and 0x1406F8700 (read). */
static void LoadPlaces(ScriptCall& Call) { ScriptScenes::GetInstance().LoadPlaces(Call.GetInt(0)); }

static void SetPlaces(ScriptCall& Call)
{
    ScriptScenes::GetInstance().SetPlaces(Call.GetInt(0), Call.GetInt(1), static_cast<ScriptScenes::Kind>(Call.GetInt(2)));
}

/** @brief What a level has for that number; the second one says what of it, 0 or 1, and both are all there is. 0x140701DF0 (read). */
static void SetLevelPlaces(ScriptCall& Call) { ScriptScenes::GetInstance().SetLevelPlaces(Call.GetInt(0)); }

/** @brief All that stands in a group has one number for the scripts from then on. 0x140701190 (read). */
static void SetSceneNumber(ScriptCall& Call) { ScriptScenes::GetInstance().SetId(Call.GetInt(0), Call.GetInt(1)); }

/** @brief A door, an area, and the number of those who keep the door shut as long as they are in there. 0x1406F8B00 (read). */
static void SetDoorGuard(ScriptCall& Call)
{
    if (CActor* const pDoor = ScriptScenes::GetInstance().Find(Call.GetInt(0)))
    {
        pDoor->HandleMessage({ CActorDoor::Message_Guard, nullptr, Call.GetInt(1), Call.GetInt(2) });
    }
}

/** @brief A group, and what of it: 0 for all. 0x1406F1840 (read). */
static void RemoveScene(ScriptCall& Call)
{
    ScriptScenes::GetInstance().RemoveGroup(Call.GetInt(0), static_cast<ScriptScenes::Kind>(Call.GetInt(1)));
}

/** @brief What to do with a door, and how. 0x1406E5F90 (read). */
static void ControlDoor(ScriptCall& Call)
{
    static constexpr int32_t kMessages[] = { CActorDoor::Message_Lock, CActorDoor::Message_Open, CActorDoor::Message_Close,
                                             CActorDoor::Message_Show };

    CActor* const pDoor = ScriptScenes::GetInstance().Find(Call.GetInt(0));
    const auto What = static_cast<uint32_t>(Call.GetInt(1));

    if (pDoor != nullptr && What < std::size(kMessages))
    {
        pDoor->HandleMessage({ kMessages[What], nullptr, Call.GetInt(2) });
    }
}

/** @brief 0x1406FCCB0 (read). */
static void SetDoorLocked(ScriptCall& Call)
{
    if (CActor* const pDoor = ScriptScenes::GetInstance().Find(Call.GetInt(0)))
    {
        pDoor->HandleMessage({ CActorDoor::Message_Lock, nullptr, Call.GetInt(1) });
    }
}

/** @brief 0x1406F8ED0 (read). */
static void SetSceneActorShown(ScriptCall& Call)
{
    if (CActor* const pActor = ScriptScenes::GetInstance().Find(Call.GetInt(0)))
    {
        pActor->SetShown(Call.GetInt(1) != 0);
    }
}

/** @brief 0x1406F8BA0 (read). */
static void SetDoorMotionShort(ScriptCall& Call)
{
    snow::StateActionOpenDoor::SetShort(Call.GetInt(0) != 0);
}

/** @brief 0x140707220 (read): slot 3, which only the companions have. */
static void LetCompanionAppear(ScriptCall& Call)
{
    if (CActorPartner* const pPartner = ScriptActors::GetInstance().FindPartner(Call.GetInt(0)))
    {
        pPartner->AppearByScript();
    }
}

static constexpr ScriptCommand kPeopleCommands[] = {
    { "_SnowStartDitherAppear", &LetCompanionAppear },
    { "_ControlDoor", &ControlDoor },
    { "_ControlBox", &ControlBox },
    { "_LoadCpfScene", &LoadPlaces },
    { "_LoadEmtScene", &LoadScene },
    { "_LoadPathScene", &LoadPathScene },
    { "_RemoveScene", &RemoveScene },
    { "_SetDoorMotionShort", &SetDoorMotionShort },
    { "_SetCpfScene", &SetPlaces },
    { "_SetDoorCheckArea", &SetDoorGuard },
    { "_SetSceneActorGroup", &SetSceneNumber },
    { "_SetEmtScene", &SetScene },
    { "_SetSnowCpfScene", &SetLevelPlaces },
    { "_SetEmtSceneActorVisible", &SetSceneActorShown },
    { "_SetLockDoor", &SetDoorLocked },
    { "_SetPlayerVisible", &SetPlayerVisible },
    { "_StartPathScene", &StartPathScene },

    { "_ActivateUniqueActor", &SetActive<true> },
    { "_DisactivateUniqueActor", &SetActive<false> },
    { "_EndActorScriptMode", &SetActorScriptMode<false, false> },
    { "_EndActorScriptModeGroupAll", &SetActorScriptMode<false, true> },
    { "_GetActorCount", &GetActorCount },
    { "_GetActorNumInScriptArea", &CountActorsInArea },
    { "_GetActorPosX", &GetPosition<false, &CVector::m_X> },
    { "_GetActorPosY", &GetPosition<false, &CVector::m_Y> },
    { "_GetActorPosZ", &GetPosition<false, &CVector::m_Z> },
    { "_GetUniqueActorPosX", &GetPosition<true, &CVector::m_X> },
    { "_GetUniqueActorPosY", &GetPosition<true, &CVector::m_Y> },
    { "_GetUniqueActorPosZ", &GetPosition<true, &CVector::m_Z> },
    { "_GetUniqueActorRotY", &GetRotationY<true> },
    { "_IsInScriptAreaUniqueActor", &IsPersonInArea },
    { "_LoadChara", &LoadModel },
    { "_LoadCharaFromScript", &LoadModelsOfTable },
    { "_PlayUniqueActorRimFlash", &PlayRimFlash },
    { "_PutActorEnemy", &PutEnemyGroup },
    { "_PutActorEnemyDelay", &PutEnemyGroupSlowly },
    { "_PutActorDamageDummy", &PutDamageDummy },
    { "_ChangeParamTableActorEnemy", &ChangeEnemyNumbers },
    { "_AddActorRangeCallback", &AddActorRangeCallback<true> },
    { "_AddActorRangeCallbackWithGroup", &AddActorRangeCallback<false> },
    { "_RemoveActorRangeCallback", &RemoveActorRangeCallback<true> },
    { "_RemoveActorRangeCallbackWithGroup", &RemoveActorRangeCallback<false> },
    { "_PutActorEnemyToEmt", &PutEnemyAtScenePoint },
    { "_PutActorEnemyToWorldDetail", &PutEnemyTurned },
    { "_GetNearPlayerEnemyNum", &CountEnemiesNearPlayer },
    { "_GetEffectPosition", &GetEffectPlace },
    { "_GetWhiteBookPosition", &GetBookPlace },
    { "_SetActorMotionWithGroup", &SetMotionOnChannel<false> },
    { "_SetUniqueActorScriptActionSetMotionWithGroup", &SetMotionOnChannel<true> },
    { "_SetUniqueActorMotionDirect", &SetUniqueMotion },
    { "_SetEmtSceneActorMotion", &SetSceneActorMotion },
    { "_PutActorEnemyToPoint", &PutAtPoint<Kind::Enemy> },
    { "_PutActorEnemyToWorld", &PutAtPlace<Kind::Enemy> },
    { "_PutActorNpcToPoint", &PutAtPoint<Kind::Common> },
    { "_PutActorNpcToWorld", &PutAtPlace<Kind::Common> },
    { "_PutModelToPoint", &PutThingAtPoint },
    { "_PutModelToWorld", &PutThingAtPlace },
    { "_PutUniqueActorToPoint", &PutAtPoint<Kind::Unique> },
    { "_PutUniqueActorToWorld", &PutAtPlace<Kind::Unique> },
    { "_RemoveActor", &RemoveActors },
    { "_RemoveActorGroups", &RemoveActorRange },
    { "_SendActorMessage", &SendMessageToActors },
    { "_SendUniqueActorMessage", &SendMessageToPerson },
    { "_SetActorMoveArea", &SetActorsArea },
    { "_SetActorPosition", &SetActorsPosition },
    { "_SetActorScriptActionLook", &LetActorLook },
    { "_SetActorScriptActionSeek", &LetActorSeek },
    { "_SetActorScriptActionSeekSetSpeed", &LetActorSeekWithSpeed },
    { "_SetActorScriptActionSetMotion", &LetActorPlayMotion },
    { "_SetActorScriptActionStay", &LetActorStay },
    { "_SetActorScriptActionTurn", &LetActorTurn },
    { "_SetModelMotion", &SetActorsMotion },
    { "_SetUniqueActorPosition", &SetPosition },
    { "_SetUniqueActorPosition2", &SetPosition },
    { "_SetUniqueActorPositionToPoint", &SetPositionToPoint },
    { "_StartActorScriptMode", &SetActorScriptMode<true, false> },
    { "_StartActorScriptModeGroupAll", &SetActorScriptMode<true, true> },
    { "_StopUniqueActorRimFlash", &StopRimFlash },
};

std::span<const ScriptCommand> GetPeopleCommands(void) noexcept
{
    return kPeopleCommands;
}
