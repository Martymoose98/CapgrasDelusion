#include "game/ScriptCommands.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/BattleStatus.h"
#include "game/BgManager.h"
#include "game/CActorPartner.h"
#include "game/CActorVehicle.h"
#include "game/CAudioMan.h"
#include "game/CLightMan.h"
#include "game/CollisionWorld.h"
#include "game/DoorInterlude.h"
#include "game/CScriptMan.h"
#include "game/EnvironmentAreas.h"
#include "game/GameProgress.h"
#include "game/GameSpeed.h"
#include "game/GroundMaterials.h"
#include "game/HitStop.h"
#include "game/Ladders.h"
#include "game/LoadingScreen.h"
#include "game/PlayableManager.h"
#include "game/ScreenEffects.h"
#include "game/ScreenFade.h"
#include "game/ScriptActors.h"
#include "game/ScriptEffects.h"
#include "game/ScriptShapes.h"
#include "game/ScriptWallLights.h"
#include "game/ShineAreas.h"
#include "game/SnowEffectMan.h"
#include "game/StageEnvironmentManager.h"
#include "game/WindAreaSettingMan.h"

/** @brief Commands about the level, those who are in it, and the picture of it. */

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr int kForwardColumn = 2;

// ---- the level --------------------------------------------------------------------------------------------------------------------------

/** @brief Parts of the level's meshes, with their collision, by their group's name. 0x14070BB00, 0x14070B9A0, 0x14015A0E0 (read). */
template <bool Shows>
static void ShowParts(ScriptCall& Call)
{
    static constexpr char kGroupName[] = "PARTS_GROUP"; // the number stands behind it
    static constexpr size_t kGroupNameLength = sizeof(kGroupName) - 1;
    static constexpr int32_t kGroupLimit = 1000;
    const char* const pName = Call.GetText(0);

    if (strncmp(pName, kGroupName, kGroupNameLength) == 0)
    {
        BgManager::GetInstance().SetPartGroupShown(static_cast<uint32_t>(atoi(pName + kGroupNameLength) % kGroupLimit), Shows);
    }
}

/** @brief A group of the level's lamps. 0x1406E3A60 and 0x1406E86B0 (read). */
template <bool IsOn>
static void SwitchLights(ScriptCall& Call)
{
    const int32_t Group = Call.GetInt(0);

    if (Group >= 0 && static_cast<size_t>(Group) < CLightMan::kGroupCount)
    {
        CLightMan::GetInstance().SetGroupOn(static_cast<uint8_t>(Group), IsOn);
    }
}

/** @brief A group of the level's effects. 0x140706EF0 and 0x140707140 (read). */
template <bool IsOn>
static void SwitchEffects(ScriptCall& Call)
{
    const uint32_t Group = static_cast<uint32_t>(Call.GetInt(0)); // a negative one is too large, as in retail
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if constexpr (IsOn)
    {
        Effects.StartGroup(Group);
    }
    else
    {
        Effects.StopGroup(Group);
    }
}

/** @brief How high the surface of the map's water is. 0x140706600 (read). */
static void SetWaterHeight(ScriptCall& Call) { snow::GroundMaterials::GetInstance().GetSettings().m_WaterHeight = Call.GetFloat(0); }

/** @brief Splashes are to be on the floor under the water. 0x1406FC3A0 (read). */
static void SetIgnoreWaterHeight(ScriptCall& Call)
{
    snow::GroundMaterials::GetInstance().GetSettings().m_bIgnoresWater = Call.GetInt(0) > 0;
}

/** @brief 0x1406FF590 (read). */
static void SetPlayerFootEffectEnable(ScriptCall& Call)
{
    snow::GroundMaterials::GetInstance().GetSettings().m_bHidesFootEffects = Call.GetInt(0) <= 0;
}

/** @brief A table of effects that stand in for others, and whether it counts. 0x1407071B0 and 0x140707170 (read). */
static void SetReplaceEffectXon(ScriptCall& Call) { SnowEffectMan::GetInstance().GetOtherNames().Choose(Call.GetText(0)); }
static void SetIsReplaceEffectName(ScriptCall& Call) { SnowEffectMan::GetInstance().GetOtherNames().SetInUse(Call.GetInt(0) != 0); }

/** @brief 0x1406F4B20 (read): the wind of another area, within some seconds. */
static void SetWindArea(ScriptCall& Call)
{
    snow::WindAreaSettingMan::GetInstance().ChangeTo(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1));
}

// ---- surroundings and time --------------------------------------------------------------------------------------------------------------

/** @brief The light, the fog and the sky of another pattern of the map, in the weather that there is. 0x140701D20 (read). */
static void SetActiveArea(ScriptCall& Call)
{
    StageEnvironmentManager::GetInstance().ChangeToPattern(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1));
}

/** @brief The same whatever the weather. 0x140701D90 (read). */
static void SetActiveAreaExactly(ScriptCall& Call)
{
    StageEnvironmentManager::GetInstance().ChangeTo(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1));
}

/** @brief Those of where the player is, at once. 0x140701D80 with 0x14040F7C0 (read). */
static void SetActiveAreaAtPlayer(ScriptCall&)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer != nullptr)
    {
        const EnvironmentArea* const pArea = EnvironmentAreas::GetInstance().Find(pPlayer->GetPosition());
        StageEnvironmentManager::GetInstance().ChangeToPattern(pArea != nullptr ? pArea->m_Pattern : EnvironmentAreas::kMapPattern, 0.0f);
    }
}

/** @brief 0x1406F1960 and 0x1406F34B0 (read). */
static void IgnoreArea(ScriptCall& Call) { EnvironmentAreas::GetInstance().Ignore(static_cast<uint32_t>(Call.GetInt(0))); }
static void IgnoreNoArea(ScriptCall&) { EnvironmentAreas::GetInstance().IgnoreNone(); }

/** @brief How fast the game goes, until a script says something else. 0x1406FB390 (read). */
static void SetGameSpeed(ScriptCall& Call) { snow::GameSpeed::GetInstance().SetLastingRate(Call.GetFloat(0)); }

/** @brief For so many frames, how fast it goes meanwhile, and how many before that nothing moves. 0x1406FC100 (read). */
static void StopForHit(ScriptCall& Call)
{
    static constexpr float kSecondsPerFrame = 0.016666668f; // 0x140ABDC14

    snow::HitStopSpec Stop = {};
    Stop.m_Seconds = Call.GetFloat(0) * kSecondsPerFrame;
    Stop.m_OtherSeconds = Stop.m_Seconds;
    Stop.m_Rate = Call.GetFloat(1);
    Stop.m_OtherRate = Call.GetFloat(2);
    Stop.m_PauseFrames = Call.GetFloat(3);
    Stop.m_Unknown14 = Call.GetInt(4) != 0 ? 1 : 0;
    Stop.m_bAlways = 1;
    snow::HitStop::GetInstance().Start(Stop, nullptr);
}

/** @brief Whether what sounds in the map begins by itself. 0x1406F8F90 (read). */
static void SetEnvironmentResumes(ScriptCall& Call) { CAudioMan::GetInstance().SetResumesEnvironment(Call.GetInt(0) != 0); }

/** @brief Whether the next loading screen is as the first one: with a sign in the place of who runs. 0x1406FE8E0 (read). */
static void SetLoadingBase(ScriptCall& Call) { LoadingScreen::GetInstance().SetAsFirst(Call.GetInt(0) == 1); }

/** @brief Whether it is black (1) or white (2), and not as the fade before it. 0x1406FE880 (read). */
static void SetLoadingColour(ScriptCall& Call)
{
    static constexpr int32_t kBlack = 1;
    static constexpr int32_t kWhite = 2;
    const int32_t Colour = Call.GetInt(0);

    LoadingScreen::GetInstance().SetWhite(Colour == kBlack || Colour == kWhite ? std::optional(Colour == kWhite) : std::nullopt);
}

// ---- effects ----------------------------------------------------------------------------------------------------------------------------

/** @brief One more PACK of them. 0x1406EDEA0 (read). */
static void LoadEffects(ScriptCall& Call)
{
    SnowEffectMan::GetInstance().LoadPack(Call.GetText(0));
}

/** @brief The first two arguments are the effect's number, then the place that it takes, or the group. */
template <bool IsSingle>
static void StartEffect(const ScriptCall& Call, const CMatrix& Where)
{
    if constexpr (IsSingle)
    {
        ScriptEffects::GetInstance().Start(Call.GetInt(1), Call.GetInt(0), Where);
    }
    else
    {
        ScriptEffects::GetInstance().StartInGroup(Call.GetInt(1), Call.GetInt(0), Where);
    }
}

/** @brief Where, and degrees to the left. 0x1406E8030 and 0x1406E75C0 (read). */
template <bool IsSingle>
static void CreateEffectAtPlace(ScriptCall& Call)
{
    static constexpr size_t kPlace = 2;
    static constexpr size_t kAngle = 5;

    CMatrix Where = tp::K_MATH::MakeRotationY(Call.GetFloat(kAngle) * kRadiansPerDegree);
    Where.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(kPlace), Call.GetFloat(kPlace + 1), Call.GetFloat(kPlace + 2) });
    StartEffect<IsSingle>(Call, Where);
}

/** @brief At a point of the map's table. 0x1406E7CD0 and 0x1406E7130 (read). */
template <bool IsSingle>
static void CreateEffectAtPoint(ScriptCall& Call)
{
    if (CMatrix Where; CScriptMan::GetInstance().FindPoint(Call.GetInt(2), Where))
    {
        StartEffect<IsSingle>(Call, Where);
    }
}

/** @brief 0x1406F19F0, 0x1406F1760 and 0x1406F1790 (read). */
static void RemoveEffect(ScriptCall& Call)
{
    ScriptEffects::GetInstance().Stop(Call.GetInt(0));
}

/** @brief 0x1406E7490 (read): the effect, and its group. */
static void CreateEffectAtCamera(ScriptCall& Call) { ScriptEffects::GetInstance().StartAtCamera(Call.GetInt(1), Call.GetInt(0)); }

/** @brief _SetUniqueEffectLoopFlag, 0x1407063F0 (read): what it calls is an empty function. */
static void DoNothingWithEffect(ScriptCall&) {}

/** @brief 0x1406EEBB0 (read): waits until the door is open. */
static bool ShowDoor(ScriptCall& Call)
{
    static constexpr int32_t kStep = 0x2E14;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        DoorInterlude::GetInstance().Start(Call.GetInt(0));
        Call.m_State.m_Step = kStep;
    }

    return DoorInterlude::GetInstance().IsOn();
}

static void RemoveEffectGroup(ScriptCall& Call)
{
    ScriptEffects::GetInstance().StopGroup(Call.GetInt(0));
}

static void RemoveEffectGroups(ScriptCall&)
{
    for (int32_t Group = 0; Group < ScriptEffects::kGroupCount; ++Group)
    {
        ScriptEffects::GetInstance().StopGroup(Group);
    }
}

/** @brief 0x140706450 (read). */
static void SetEffectScale(ScriptCall& Call)
{
    ScriptEffects::GetInstance().SetScale(Call.GetInt(0), Call.GetFloat(1));
}

/** @brief Where it is, and degrees to the left; four zeros when it is over. 0x1406EC840 (read). */
static void GetEffectPosition(ScriptCall& Call)
{
    CMatrix Where;
    const bool IsThere = ScriptEffects::GetInstance().GetPlace(Call.GetInt(0), Where);
    const CVector Position = Where.GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Forward = Where.GetColumn(kForwardColumn);

    Call.Answer(Position.m_X);
    Call.m_Answers.Add(Position.m_Y);
    Call.m_Answers.Add(Position.m_Z);
    Call.m_Answers.Add(IsThere ? atan2f(Forward.m_X, Forward.m_Z) / kRadiansPerDegree : 0.0f);
}

// ---- walls that nobody sees -------------------------------------------------------------------------------------------------------------

/** @brief What a wall is there for, by the scripts' number. The table at 0x1406E68BC (read). */
static CollisionGroup GetWallGroup(int32_t Number) noexcept
{
    static constexpr CollisionGroup kGroups[] = { CollisionGroup::CharacterWall, CollisionGroup::Wall,    CollisionGroup::Floor,
                                                  CollisionGroup::Solid,         CollisionGroup::Trigger, CollisionGroup::Box,
                                                  CollisionGroup::ComputerWall };

    return static_cast<uint32_t>(Number) < std::size(kGroups) ? kGroups[Number] : CollisionGroup::CharacterWall;
}

/** @brief The group by which it is taken away, what it is for, then its middle: all three begin like this. */
static CVector GetWallCenter(const ScriptCall& Call) noexcept
{
    static constexpr size_t kCenter = 2;

    return { Call.GetFloat(kCenter), Call.GetFloat(kCenter + 1), Call.GetFloat(kCenter + 2) };
}

static constexpr size_t kWallSize = 5;

/** @brief The whole size, and degrees to the left. 0x1406E6680 with 0x1404273C0 (read). */
static void CreateWallBox(ScriptCall& Call)
{
    static constexpr size_t kAngle = 8;

    cgl::collision::TurnedBox Box;
    Box.m_Rotation = tp::K_MATH::MakeRotation({ 0.0f, Call.GetFloat(kAngle) * kRadiansPerDegree, 0.0f });
    Box.m_Center = GetWallCenter(Call);
    Box.m_HalfSize = CVector{ Call.GetFloat(kWallSize), Call.GetFloat(kWallSize + 1), Call.GetFloat(kWallSize + 2) } * 0.5f;

    cgl::collision::ShapeSet Shape;
    Shape.AddBox(Box, 0);
    ScriptShapes::GetInstance().Add(Call.GetInt(0), GetWallGroup(Call.GetInt(1)), std::move(Shape));
}

/** @brief Upright, with its height without the ends, and its radius. 0x1406E6AE0 with 0x140427630 (read). */
static void CreateWallCapsule(ScriptCall& Call)
{
    const CVector Center = GetWallCenter(Call);
    const CVector Half = { 0.0f, Call.GetFloat(kWallSize) * 0.5f, 0.0f };

    cgl::collision::Capsule Capsule;
    static_cast<cgl::collision::Segment&>(Capsule) = cgl::collision::MakeSegment(Center + Half, Center - Half);
    Capsule.m_Radius = Call.GetFloat(kWallSize + 1);

    cgl::collision::ShapeSet Shape;
    Shape.AddCapsule(Capsule, 0);
    ScriptShapes::GetInstance().Add(Call.GetInt(0), GetWallGroup(Call.GetInt(1)), std::move(Shape));
}

/** @brief 0x1406E6E30 with 0x140427F60 (read). */
static void CreateWallSphere(ScriptCall& Call)
{
    cgl::collision::ShapeSet Shape;
    Shape.AddSphere({ GetWallCenter(Call), Call.GetFloat(kWallSize) }, 0);
    ScriptShapes::GetInstance().Add(Call.GetInt(0), GetWallGroup(Call.GetInt(1)), std::move(Shape));
}

/** @brief 0x1406F1720 and 0x1406F1750 (read). */
static void RemoveWalls(ScriptCall& Call)
{
    ScriptShapes::GetInstance().RemoveGroup(Call.GetInt(0));
}

static void RemoveAllWalls(ScriptCall&)
{
    ScriptShapes::GetInstance().Clear();
}

/** @brief Whether they light up where the player runs into them. 0x1406F4CD0 (read). */
static void SetWallLights(ScriptCall& Call) { ScriptWallLights::GetInstance().SetOn(Call.GetInt(0) != 0); }

// ---- the player -------------------------------------------------------------------------------------------------------------------------

/** @brief One of the three numbers of the player's place; 0 without a player. 0x1406EBBA0 (read) and the two like it. */
template <float tp::K_MATH::CVector::*Axis>
static void GetPlayerPosition(ScriptCall& Call)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    Call.Answer(pPlayer != nullptr ? pPlayer->GetPosition().*Axis : 0.0f);
}

/** @brief Which way the player looks: degrees to the left, 0 without one. 0x1406EBCF0 (read). */
static void GetPlayerRotationY(ScriptCall& Call)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        Call.Answer(0.0f);
        return;
    }

    const CVector Forwards = pPlayer->GetMatrix().GetColumn(kForwardColumn);

    Call.Answer(atan2f(Forwards.m_X, Forwards.m_Z) / kRadiansPerDegree);
}

// Of the life commands retail answers 0 without a player, and the ones that set it do nothing then.

static bool HasPlayer(void) noexcept
{
    return snow::PlayableManager::GetInstance().GetPlayer() != nullptr;
}

/** @brief 0x1406EBA70, 0x1406EBB50 and 0x1406EBAC0 (read). */
static void GetPlayerLife(ScriptCall& Call)
{
    Call.Answer(HasPlayer() ? GameProgress::GetInstance().GetLife() : 0);
}

static void GetPlayerMaxLife(ScriptCall& Call)
{
    Call.Answer(HasPlayer() ? GameProgress::GetInstance().GetMaxLife() : 0);
}

static void GetPlayerLifeRate(ScriptCall& Call)
{
    const GameProgress& Progress = GameProgress::GetInstance();

    Call.Answer(HasPlayer() ? static_cast<float>(Progress.GetLife()) / static_cast<float>(Progress.GetMaxLife()) : 0.0f);
}

/** @brief 0x1406FF960 and 0x1406FFAE0 (read), but for a player who cannot die, who would keep 1. */
static void SetPlayerLife(ScriptCall& Call)
{
    if (HasPlayer())
    {
        GameProgress::GetInstance().SetLife(Call.GetInt(0));
        capgras::Log("the player's life is %d now", GameProgress::GetInstance().GetLife());
    }
}

static void SetPlayerLifeRate(ScriptCall& Call)
{
    if (HasPlayer())
    {
        GameProgress& Progress = GameProgress::GetInstance();
        Progress.SetLife(static_cast<int32_t>(static_cast<float>(Progress.GetMaxLife()) * Call.GetFloat(0)));
        capgras::Log("the player's life is %d now", Progress.GetLife());
    }
}

/** @brief The player at another place, on the floor there. 0x140700000 (read). */
static void SetPlayerPosition(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(3) * kRadiansPerDegree);
        Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
        pPlayer->PlaceAt(Place, true);
    }
}

/** @brief The player at a point of the map's table, as high as that is. 0x140700270 (read). */
static void SetPlayerPositionToPoint(ScriptCall& Call)
{
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    CMatrix Place;

    if (pPlayer != nullptr && CScriptMan::GetInstance().FindPoint(Call.GetInt(0), Place))
    {
        pPlayer->PlaceAt(Place, false);
    }
}

// ---- the picture ---------------------------------------------------------------------------------------------------------------------

/**
 * @brief The picture comes out of a colour, or goes into it. 0x1406E8F40 and 0x1406E9160 (read), which know three of them. The third value
 * chooses a number for the fade, 26, 28 or 32, which retail keeps at +0x15C and never asks for: the fade is always above the gauges and
 * the small map, and below talks and captions (GameWindows::Side).
 */
template <void (ScreenFade::*Change)(ScreenFade::Colour, float) noexcept>
static void Fade(ScriptCall& Call)
{
    const auto Colour = static_cast<ScreenFade::Colour>(Call.GetInt(1));

    switch (Colour)
    {
    case ScreenFade::Colour::Black:
    case ScreenFade::Colour::White:
    case ScreenFade::Colour::OtherWhite:
        (ScreenFade::GetInstance().*Change)(Colour, Call.GetFloat(0));
        break;

    default:
        break;
    }
}

/** @brief The picture comes out of whatever colour covers it. 0x1406E9000 (read). */
static void FadeInAuto(ScriptCall& Call)
{
    ScreenFade& Cover = ScreenFade::GetInstance();

    if (Cover.GetCover() != 0.0f && Cover.HasSettled())
    {
        Cover.ShowPicture(Cover.GetColour(), Call.GetFloat(0));
    }
}

/**
 * @brief Waits until the data for the light between the surfaces is where it belongs. 0x14070C0B0 (read). tp::gi::GiManager takes it in at
 * once here, so there is nothing to wait for.
 */
static bool WaitForSurfaceLight(ScriptCall&)
{
    return false;
}

/** @brief 0x1406E92E0 (read). Something can also cut it short (+0x142), which nothing that is built does. */
static bool WaitForFade(ScriptCall&)
{
    return !ScreenFade::GetInstance().IsDone();
}

/** @brief 0x1406F6DB0 (read). */
static void SetBattleField(ScriptCall& Call)
{
    snow::BattleStatus::GetInstance().SetForced(Call.GetInt(0) != 0, snow::PlayableManager::GetInstance().FindBattleSetting());
}

/** @brief 0x1406F9000 and 0x1406F8A20 (read): nobody gets on a ladder that is off, and whoever is on it falls. */
template <bool IsOn>
static void SwitchLadder(ScriptCall& Call)
{
    Ladders::GetInstance().SetEnabled(Call.GetInt(0), IsOn);
}

/** @brief A place, how long the way is, how strong it is, and for how many seconds. 0x140700C60 (read). */
static void SetRadialBlur(ScriptCall& Call)
{
    const snow::ScreenEffects::Blur Look = { Call.GetFloat(3) * snow::ScreenEffects::kLengthScale, Call.GetFloat(4) };
    snow::ScreenEffects::GetInstance().SetRadialBlur({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) }, Look, Call.GetFloat(5));
}

/** @brief The same, with the length as it is, and how it grows with the way from the place. 0x140700DA0 (read). */
static void SetRadialBlurWithPower(ScriptCall& Call)
{
    const snow::ScreenEffects::Blur Look = { Call.GetFloat(3), Call.GetFloat(4), Call.GetFloat(6) };
    snow::ScreenEffects::GetInstance().SetRadialBlur({ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) }, Look, Call.GetFloat(5));
}

/** @brief 0x1406F87D0 (read). */
static void SetCrossFade(ScriptCall& Call)
{
    snow::ScreenEffects::GetInstance().SetCrossFade(Call.GetFloat(0));
}

// ---- where the sun reaches -------------------------------------------------------------------------------------------------------------

/** @brief 0x140701990, 0x1406F18D0 and 0x1406F3520 (read). */
static void SetShineArea(ScriptCall& Call) { ShineAreas::GetInstance().Set(Call.GetInt(0), Call.GetFloat(1)); }
static void RemoveShineArea(ScriptCall& Call) { ShineAreas::GetInstance().Remove(Call.GetInt(0)); }
static void ReverseShineArea(ScriptCall&) { ShineAreas::GetInstance().Reverse(); }

/** @brief A mesh of the level by its name. 0x1407023C0 (read). */
static void SetMeshShown(ScriptCall& Call) { BgManager::GetInstance().SetMeshShown(Call.GetText(0), Call.GetInt(1) != 0); }

/**
 * @brief Like _CreateUniqueEffectToWorld, but on the ground that is nearest above or below the place. (effect, number, place, degrees,
 * size). 0x1406E82D0 (read); that the last is a size and that 0 is none are inferred.
 */
static void CreateEffectOnGround(ScriptCall& Call)
{
    static constexpr size_t kPlace = 2;
    static constexpr size_t kAngle = 5;
    static constexpr float kStep = 1.0f;      // metres, in both directions
    static constexpr float kFarthest = 100.0f; // 0x140D4F0B8

    CVector Place = { Call.GetFloat(kPlace), Call.GetFloat(kPlace + 1), Call.GetFloat(kPlace + 2) };
    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t Ground = ToMask(CollisionGroup::Floor);

    for (float Way = 0.0f; Way < kFarthest; Way += kStep)
    {
        const auto Find = [&](float From, float To)
        { return World.CheckLine({ Place.m_X, Place.m_Y + From, Place.m_Z }, { Place.m_X, Place.m_Y + To, Place.m_Z }, Ground); };

        const CollisionHit Below = Find(kStep - Way, -Way);
        const CollisionHit Above = Below.m_bHit ? Below : Find(Way + kStep, Way);

        if (Above.m_bHit)
        {
            Place = Above.m_Point;
            break;
        }
    }

    CMatrix Where = tp::K_MATH::MakeRotationY(Call.GetFloat(kAngle) * kRadiansPerDegree);
    Where.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    StartEffect<true>(Call, Where);
}

/** @brief (effect, person, place on them): it goes along with them. 0x1406E74F0 (read). */
static void CreateEffectOnPerson(ScriptCall& Call)
{
    CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(1));
    const auto Effect = static_cast<uint32_t>(Call.GetInt(0));

    if (auto* const pPartner = dynamic_cast<CActorPartner*>(pActor))
    {
        pPartner->GetOwnEffects().Add(*pPartner, Effect, Call.GetInt(2));
    }
    else if (auto* const pPerson = dynamic_cast<CActorVehicle*>(pActor))
    {
        pPerson->GetOwnEffects().Add(*pPerson, Effect, Call.GetInt(2));
    }
    else if (pActor != nullptr)
    {
        capgras::NotBuilt(0x1406E74F0, "an effect that goes along with the player");
    }
}

static constexpr ScriptCommand kWorldCommands[] = {
    { "_CreateUniqueEffectToWorldAG", &CreateEffectOnGround },
    { "_CreateEffectToUniqueActor", &CreateEffectOnPerson },
    { "_SetShineArea", &SetShineArea },
    { "_RemoveShineArea", &RemoveShineArea },
    { "_ReverseShineArea", &ReverseShineArea },
    { "_SetTerrainModelVisible", &SetMeshShown },
    { "_SetSnowActiveArea", &SetActiveArea },
    { "_SetSnowActiveAreaByPlayerPosition", &SetActiveAreaAtPlayer },
    { "_SetSnowActiveAreaNonWeather", &SetActiveAreaExactly },
    { "_RemoveSnowEnvAreaCallback", &IgnoreArea },
    { "_ResetSnowEnvCallbacks", &IgnoreNoArea },
    { "_SetGameSpeed", &SetGameSpeed },
    { "_SetHitStop", &StopForHit },
    { "_SetEnableAutoResumeEnv", &SetEnvironmentResumes },
    { "_SetNowLoadingBaseType", &SetLoadingBase },
    { "_SetNowLoadingBackType", &SetLoadingColour },
    { "_ActivateLightWithGroup", &SwitchLights<true> },
    { "_DeactivateLightWithGroup", &SwitchLights<false> },
    { "_CreateEffect", &CreateEffectAtPoint<false> },
    { "_CreateEffectToWorld", &CreateEffectAtPlace<false> },
    { "_CreateUniqueEffect", &CreateEffectAtPoint<true> },
    { "_CreateUniqueEffectToWorld", &CreateEffectAtPlace<true> },
    { "_GetUniqueEffectPosition", &GetEffectPosition },
    { "_LoadEffectData", &LoadEffects },
    { "_SetBattleField", &SetBattleField },
    { "_SetCrossFade", &SetCrossFade },
    { "_SetDisableLadder", &SwitchLadder<false> },
    { "_SetEnableLadder", &SwitchLadder<true> },
    { "_SetRadialBlur", &SetRadialBlur },
    { "_SetRadialBlurSnow", &SetRadialBlurWithPower },
    { "_CreateEffectToCamera", &CreateEffectAtCamera },
    { "_PlayBioDoor", &ShowDoor },
    { "_SetUniqueEffectLoopFlag", &DoNothingWithEffect },
    { "_RemoveEffect", &RemoveEffectGroup },
    { "_RemoveEffectAll", &RemoveEffectGroups },
    { "_RemoveUniqueEffect", &RemoveEffect },
    { "_SetUniqueEffectScale", &SetEffectScale },
    { "_CreateCollisionBox", &CreateWallBox },
    { "_CreateCollisionCapsule", &CreateWallCapsule },
    { "_CreateCollisionSphere", &CreateWallSphere },
    { "_RemoveCollision", &RemoveWalls },
    { "_RemoveCollisionAll", &RemoveAllWalls },
    { "_SetActiveArea", &SetWindArea },
    { "_SetActiveScriptCollisionHitEffect", &SetWallLights },
    { "_SetIgnoreWaterHeight", &SetIgnoreWaterHeight },
    { "_SetPlayerFootEffectEnable", &SetPlayerFootEffectEnable },
    { "_SetWaterHeight", &SetWaterHeight },
    { "_SnowCreateEnvironmentEffect", &SwitchEffects<true> },
    { "_SnowRemoveEnvironmentEffect", &SwitchEffects<false> },
    { "_SnowSetIsReplaceEffectName", &SetIsReplaceEffectName },
    { "_SnowSetReplaceEffectXon", &SetReplaceEffectXon },
    { "_TerrainPartsInvisible", &ShowParts<false> },
    { "_TerrainPartsVisible", &ShowParts<true> },
    { "_FadeIn", &Fade<&ScreenFade::ShowPicture> },
    { "_FadeInAuto", &FadeInAuto },
    { "_FadeOut", &Fade<&ScreenFade::HidePicture> },
    { "_FadeWait", &WaitForFade },
    { "_WaitGITrans", &WaitForSurfaceLight },

    { "_GetPlayerLife", &GetPlayerLife },
    { "_GetPlayerLifeRate", &GetPlayerLifeRate },
    { "_GetPlayerMaxLife", &GetPlayerMaxLife },
    { "_GetPlayerRotationY", &GetPlayerRotationY },
    { "_SetPlayerLife", &SetPlayerLife },
    { "_SetPlayerLifeRate", &SetPlayerLifeRate },
    { "_SetPlayerPosition", &SetPlayerPosition },
    { "_SetPlayerPositionToPoint", &SetPlayerPositionToPoint },
    { "_GetPlayerPosX", &GetPlayerPosition<&tp::K_MATH::CVector::m_X> },
    { "_GetPlayerPosY", &GetPlayerPosition<&tp::K_MATH::CVector::m_Y> },
    { "_GetPlayerPosZ", &GetPlayerPosition<&tp::K_MATH::CVector::m_Z> },
};

std::span<const ScriptCommand> GetWorldCommands(void) noexcept
{
    return kWorldCommands;
}
