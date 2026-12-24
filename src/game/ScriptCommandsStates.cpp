#include <cmath>
#include <numbers>
#include <type_traits>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CActorPartner.h"
#include "game/CActorVehicle.h"
#include "game/CScriptMan.h"
#include "game/CollisionWorld.h"
#include "game/CompanionMan.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"
#include "game/ScriptScenes.h"

/** @brief Commands about how somebody is: life, whether they can be hurt or seen, where they are, and what a companion may do. */

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using Parameters = Param::ParameterSetAccessor;

static constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;

/** @brief All who have the number of the script's. */
template <typename Function>
static void ForAll(int32_t Id, const Function& What)
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    for (size_t Index = 0; CActor* const pActor = Actors.Find(Id, Index); ++Index)
    {
        What(*pActor);
    }
}

/** @brief The one that has a number of its own. */
static CActor* FindUnique(const ScriptCall& Call) noexcept { return ScriptActors::GetInstance().FindUnique(Call.GetInt(0)); }

/** @brief The numbers of somebody who can be fought, or null. */
static Parameters* GetParameters(const CActor* pActor) noexcept
{
    const auto* const pBody = dynamic_cast<const CActorBodyBase*>(pActor);

    return pBody != nullptr ? pBody->GetParameters() : nullptr;
}

// ---- life -------------------------------------------------------------------------------------------------------------------------------

/** @brief Who has no life left is dead from then on; who cannot die keeps 1. 0x140114900 (read). */
static void SetLife(Parameters& Whose, int32_t Value)
{
    Whose.SetLife(Value <= 0 && Whose.Is(Parameters::Flag_NeverDies) ? 1 : Value);
    Whose.SetFlag(Parameters::Flag_Alive, Whose.GetLife() > 0);
}

/** @brief One of the numbers of the first of them; no answer without one. 0x1406E9FA0 and 0x1406EA0D0 (read). */
template <int32_t (Parameters::*Get)(void) const>
static void GetNumber(ScriptCall& Call)
{
    if (const Parameters* const pNumbers = GetParameters(ScriptActors::GetInstance().Find(Call.GetInt(0))))
    {
        Call.Answer((pNumbers->*Get)());
    }
}

/** @brief From 0 to 1. 0x1406EA020 (read). */
static void GetLifeShare(ScriptCall& Call)
{
    if (const Parameters* const pNumbers = GetParameters(ScriptActors::GetInstance().Find(Call.GetInt(0))))
    {
        Call.Answer(static_cast<float>(pNumbers->GetLife()) / static_cast<float>(pNumbers->GetMaxLife()));
    }
}

/** @brief 0x1406EC5A0 (read). */
static void GetUniqueMaxLife(ScriptCall& Call)
{
    const Parameters* const pNumbers = GetParameters(FindUnique(Call));
    Call.Answer(pNumbers != nullptr ? pNumbers->GetMaxLife() : 0);
}

/** @brief 0x1406F51C0 with 0x14014CBC0 (read). */
static void SetLifeOfAll(ScriptCall& Call)
{
    // Not of those who are no more than things of the level.
    static constexpr uint32_t kKinds = CActor::Kind_Player | CActor::Kind_Companion | CActor::Kind_Enemy | CActor::Kind_Unknown10 |
                                       CActor::Kind_Person | CActor::Kind_Unknown800;

    ForAll(Call.GetInt(0),
           [&Call](CActor& Actor)
           {
               Parameters* const pNumbers = GetParameters(&Actor);

               if (pNumbers != nullptr && (Actor.GetKind() & kKinds) != 0)
               {
                   SetLife(*pNumbers, Call.GetInt(1));
               }
           });
}

/** @brief 0x140702FB0 (read). */
static void SetUniqueLife(ScriptCall& Call)
{
    if (Parameters* const pNumbers = GetParameters(FindUnique(Call)))
    {
        SetLife(*pNumbers, Call.GetInt(1));
    }
}

/** @brief A share of all its life. 0x140703130 (read). */
static void SetUniqueLifeShare(ScriptCall& Call)
{
    static constexpr float kRound = 0.5f;

    if (Parameters* const pNumbers = GetParameters(FindUnique(Call)))
    {
        SetLife(*pNumbers, static_cast<int32_t>(static_cast<float>(pNumbers->GetMaxLife()) * Call.GetFloat(1) + kRound));
    }
}

/** @brief 0x1406E3BE0, 0x1406E3B30, 0x1406E3D40 and 0x1406E3C90 (read): only for those who fight or live in a map. */
template <Parameters::Flag Which, bool IsOn>
static void SetFlagOfAll(ScriptCall& Call)
{
    ForAll(Call.GetInt(0),
           [](CActor& Actor)
           {
               if (Parameters* const pNumbers = dynamic_cast<CActorVehicle*>(&Actor) != nullptr ? GetParameters(&Actor) : nullptr)
               {
                   pNumbers->SetFlag(Which, IsOn);
               }
           });
}

/** @brief The player or a companion keeps the last bit of life. 0x140702E40 (read). */
static void SetKeepsLife(ScriptCall& Call)
{
    CActor* const pActor = FindUnique(Call);
    const bool Goes = dynamic_cast<const snow::ActorPlayable*>(pActor) != nullptr || dynamic_cast<const CActorPartner*>(pActor) != nullptr;

    if (Parameters* const pNumbers = Goes ? GetParameters(pActor) : nullptr)
    {
        pNumbers->SetFlag(Parameters::Flag_NeverDies, Call.GetInt(1) != 0);
    }
}

/** @brief Nothing hits them for so many seconds. 0x140702DD0 (read). */
static void SetUnhittable(ScriptCall& Call)
{
    if (CActor* const pActor = FindUnique(Call))
    {
        pActor->SetUnhittableTime(Call.GetFloat(1));
    }
}

/** @brief 0x1406F8A50 and 0x1406FC330 (read): the player does not lock on to the first of them, or their shots do not turn to them. */
template <void (CActor::*Set)(bool) noexcept>
static void SetIgnored(ScriptCall& Call)
{
    if (CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0)))
    {
        (pActor->*Set)(Call.GetInt(1) > 0);
    }
}

// ---- to be seen, to be there ------------------------------------------------------------------------------------------------------------

/** @brief 0x1406F6AB0 (read). */
static void SetShownOfAll(ScriptCall& Call)
{
    ForAll(Call.GetInt(0), [&Call](CActor& Actor) { Actor.SetShown(Call.GetInt(1) != 0); });
}

/** @brief Its model, and nothing else about it. 0x1407031D0 (read). */
static void SetUniqueModelShown(ScriptCall& Call)
{
    if (auto* const pModel = dynamic_cast<CActorModelBase*>(FindUnique(Call)))
    {
        pModel->SetModelShown(Call.GetInt(1) != 0);
    }
}

/** @brief At once, and not at the end of the frame, which makes no difference here. 0x1406F1430 (read). */
static void RemoveAll(ScriptCall& Call)
{
    if (Call.GetInt(0) >= 0)
    {
        ScriptActors::GetInstance().Remove(Call.GetInt(0));
    }
}

/** @brief All of a kind, by the number of its bit. 0x1406F15D0 with 0x14014C150 (read). */
static void RemoveKind(ScriptCall& Call)
{
    const uint32_t Kind = 1u << (static_cast<uint32_t>(Call.GetInt(0)) & 31u);

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & Kind) != 0)
        {
            ActorMan::GetInstance().Remove(*Actor);
        }
    }
}

/** @brief Whatever they were doing is over. 0x140702B40 (read). */
static void ResetUnique(ScriptCall& Call)
{
    if (CActor* const pActor = FindUnique(Call))
    {
        pActor->ResetStatus();
    }
}

/** @brief The same for all of a kind, by the number of its bit, or below 0 for everybody. 0x1406F89A0 with 0x14014CB10 (read). */
static void ResetKind(ScriptCall& Call)
{
    static constexpr uint32_t kEverybody = 0xFFFF;

    const uint32_t Kinds = Call.GetInt(0) < 0 ? kEverybody : 1u << (static_cast<uint32_t>(Call.GetInt(0)) & 31u);

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if (Actor->IsAlive() && (Actor->GetKind() & Kinds) != 0)
        {
            Actor->ResetStatus();
        }
    }

    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if ((Kinds & CActor::Kind_Player) != 0 && pPlayer != nullptr)
    {
        pPlayer->ResetStatus();
    }
}

// ---- where they are ---------------------------------------------------------------------------------------------------------------------

/** @brief Degrees to the left in the world. 0x1406EA430 (read). */
static void GetYaw(ScriptCall& Call)
{
    if (const CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0)))
    {
        const CVector Forward = pActor->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
        Call.Answer(std::atan2(Forward.m_X, Forward.m_Z) * kDegreesPerRadian);
    }
}

/** @brief The first of them to a point of the map's table. 0x1406F5930 (read). */
static void PlaceAtPoint(ScriptCall& Call)
{
    CActor* const pActor = ScriptActors::GetInstance().Find(Call.GetInt(0));
    CMatrix Place;

    if (pActor != nullptr && CScriptMan::GetInstance().FindPoint(Call.GetInt(1), Place))
    {
        pActor->PlaceAt(Place, false);
    }
}

/** @brief Between two of them, if the script wants that only over the ground; 0 without them. 0x1406EC140 (read). */
static void GetDistanceBetween(ScriptCall& Call)
{
    const CActor* const pFirst = FindUnique(Call);
    const CActor* const pSecond = ScriptActors::GetInstance().FindUnique(Call.GetInt(1));
    CVector Way = pFirst != nullptr && pSecond != nullptr ? pFirst->GetPosition() - pSecond->GetPosition() : CVector();

    if (Call.GetInt(2) != 0)
    {
        Way.m_Y = 0.0f;
    }

    Call.Answer(tp::K_MATH::GetLength(Way));
}

/** @brief 0x1406EC000 (read). */
static void GetDistanceFromPlace(ScriptCall& Call)
{
    const CActor* const pActor = FindUnique(Call);
    const CVector Place = { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) };
    Call.Answer(pActor != nullptr ? tp::K_MATH::GetLength(pActor->GetPosition() - Place) : 0.0f);
}

/** @brief Whether there is ground within ten metres under them, and how high it is. 0x1406EC2A0 and 0x1406E9D70 (read). */
template <bool IsUnique>
static void GetGroundHeight(ScriptCall& Call)
{
    static constexpr float kDepth = 10.0f;
    static constexpr float kAbove = 0.1f;

    const CActor* const pActor = IsUnique ? FindUnique(Call) : ScriptActors::GetInstance().Find(Call.GetInt(0));
    const uint32_t Groups = ToMask(CollisionGroup::Floor) | (Call.GetInt(1) > 0 ? ToMask(CollisionGroup::Wall) : 0u);
    CollisionHit Ground;

    if (pActor != nullptr)
    {
        const CVector From = pActor->GetPosition() + CVector{ 0.0f, kAbove, 0.0f };
        Ground = CollisionWorld::GetInstance().CheckRay(From, { 0.0f, -1.0f, 0.0f }, kDepth, Groups);
    }

    Call.Answer(Ground.m_bHit ? 1 : 0);
    Call.m_Answers.Add(Ground.m_bHit ? Ground.m_Point.m_Y : 0.0f);
}

/** @brief How many there are with the numbers from one to another. 0x1406E9C80 (read). */
static void CountGroups(ScriptCall& Call)
{
    int32_t Count = 0;

    for (int32_t Id = Call.GetInt(0); Id <= Call.GetInt(1); ++Id)
    {
        Count += ScriptActors::GetInstance().Count(Id);
    }

    Call.Answer(Count);
}

// ---- companions -------------------------------------------------------------------------------------------------------------------------

/** @brief A switch of one who goes along. 0x140702B80, 0x140702CB0, 0x140702D60 and 0x140706250 (read), the last for the player, too. */
template <void (CActorPartner::*Set)(bool) noexcept>
static void SetOfPartner(ScriptCall& Call)
{
    if (auto* const pPartner = dynamic_cast<CActorPartner*>(FindUnique(Call)))
    {
        (pPartner->*Set)(Call.GetInt(1) != 0);
    }
}

static CActorPartner* FindKaine(void) noexcept { return CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine); }

/** @brief 0x1406FC810 to 0x1406FC8B0 (read). */
template <void (CActorPartner::*Set)(bool) noexcept, bool Value>
static void SetOfKaine(ScriptCall&)
{
    if (CActorPartner* const pKaine = FindKaine())
    {
        (pKaine->*Set)(Value);
    }
}

/** @brief Not at the side of the player at once when she is too far behind. 0x1406FCBF0 (read). */
static void SetNoWarp(ScriptCall& Call)
{
    if (CActorPartner* const pKaine = FindKaine())
    {
        pKaine->SetMayWarp(Call.GetInt(0) <= 0);
    }
}

/** @brief 0x140702C30 (read). */
static void SetFixedLevel(ScriptCall& Call)
{
    if (auto* const pPartner = dynamic_cast<CActorPartner*>(FindUnique(Call)))
    {
        pPartner->SetFixedLevel(Call.GetInt(1));
    }
}

/** @brief 0 is with the player; 1 and 2 are modes of her own for fights. 0x1406FC8C0 with 0x140143940 (read). */
static void SetKaineMode(ScriptCall& Call)
{
    if (CActorPartner* const pKaine = FindKaine())
    {
        pKaine->SetFightMode(static_cast<CActorPartner::FightMode>(Call.GetInt(0)));
    }
}

/** @brief 0x1406F69E0 (read): whether they throw a shadow in the light of lamps. */
static void SetLampShadow(ScriptCall& Call)
{
    ForAll(Call.GetInt(0),
           [&Call](CActor& Actor)
           {
               if (auto* const pModel = dynamic_cast<CActorModelBase*>(&Actor))
               {
                   pModel->SetThrowsLampShadow(Call.GetInt(1) != 0);
               }
           });
}

/** @brief 0x1406F8CB0 (read): the same for something out of a scene of the map. */
static void SetLampShadowOfScene(ScriptCall& Call)
{
    if (auto* const pModel = dynamic_cast<CActorModelBase*>(ScriptScenes::GetInstance().Find(Call.GetInt(0))))
    {
        pModel->SetThrowsLampShadow(Call.GetInt(1) != 0);
    }
}

std::span<const ScriptCommand> GetStateCommands(void) noexcept
{
    static constexpr ScriptCommand kCommands[] = {
        { "_ActorGutsOff", &SetFlagOfAll<Parameters::Flag_NeverDies, false> },
        { "_ActorGutsOn", &SetFlagOfAll<Parameters::Flag_NeverDies, true> },
        { "_ActorInvincibleOff", &SetFlagOfAll<Parameters::Flag_Invulnerable, false> },
        { "_ActorInvincibleOn", &SetFlagOfAll<Parameters::Flag_Invulnerable, true> },
        { "_GetActorLife", &GetNumber<&Parameters::GetLife> },
        { "_GetActorLifeRate", &GetLifeShare },
        { "_GetActorMaxLife", &GetNumber<&Parameters::GetMaxLife> },
        { "_GetUniqueActorMaxLife", &GetUniqueMaxLife },
        { "_SetActorLife", &SetLifeOfAll },
        { "_SetUniqueActorInvincible", &SetUnhittable },
        { "_SetUniqueActorKeepLife", &SetKeepsLife },
        { "_SetUniqueActorLife", &SetUniqueLife },
        { "_SetUniqueActorLifeRate", &SetUniqueLifeShare },

        { "_SetActorSpotLightShadowEnable", &SetLampShadow },
        { "_SetEmtActorSpotLightShadowEnable", &SetLampShadowOfScene },

        { "_RemoveActorForce", &RemoveAll },
        { "_RemoveActorTypes", &RemoveKind },
        { "_SetActorVisible", &SetShownOfAll },
        { "_SetDefaultStatusActorClass", &ResetKind },
        { "_SetDisableLockOnTargetActor", &SetIgnored<&CActor::SetNeverLocked> },
        { "_SetIgnoreHomingTargetActor", &SetIgnored<&CActor::SetNeverHomedAt> },
        { "_SetUniqueActorDefaultStatus", &ResetUnique },
        { "_SetUniqueActorModelVisible", &SetUniqueModelShown },

        { "_GetActorCountGroups", &CountGroups },
        { "_GetActorGroundHeight", &GetGroundHeight<false> },
        { "_GetActorRotationY", &GetYaw },
        { "_GetUniqueActorDistanceFromPosition", &GetDistanceFromPlace },
        { "_GetUniqueActorDistanceFromUniqueActor", &GetDistanceBetween },
        { "_GetUniqueActorGroundHeight", &GetGroundHeight<true> },
        { "_SetActorPositionToPoint", &PlaceAtPoint },

        { "_SetKaineAttackDisable", &SetOfKaine<&CActorPartner::SetMayAttack, false> },
        { "_SetKaineAttackEnable", &SetOfKaine<&CActorPartner::SetMayAttack, true> },
        { "_SetKaineMagicDisable", &SetOfKaine<&CActorPartner::SetMayUseMagic, false> },
        { "_SetKaineMagicEnable", &SetOfKaine<&CActorPartner::SetMayUseMagic, true> },
        { "_SetKaineMode", &SetKaineMode },
        { "_SetUniqueActorFixLevel", &SetFixedLevel },
        { "_SetKaineWarpDisable", &SetNoWarp },
        { "_SetUniqueActorEnableCommand", &SetOfPartner<&CActorPartner::SetMayAttack> },
        { "_SetUniqueActorForceHinder", &SetOfPartner<&CActorPartner::SetAlwaysInWay> },
        { "_SetUniqueActorForceInArea", &SetOfPartner<&CActorPartner::SetNeverLeavesArea> },
    };

    return kCommands;
}
