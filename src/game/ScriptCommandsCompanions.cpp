#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/CActorHumanNpc.h"
#include "game/CompanionMan.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/TalkGestures.h"
#include "game/WeaponMan.h"

/** @brief What the scripts do with those who go with the player, and with what the player carries and looks at. */

using snow::ActorPlayable;
using snow::player_neck_controller;

static ActorPlayable* GetPlayer(void) noexcept { return snow::PlayableManager::GetInstance().GetPlayer(); }

// ---- the weapon -------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1407008E0 and 0x140700930 (read), by the number of the item. Retail loads the model only in the second. */
static void SetWeapon(ScriptCall& Call)
{
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Call.GetInt(0));

    if (Weapon < 0)
    {
        return;
    }

    WeaponMan::GetInstance().Choose(Weapon);

    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->OnWeaponChange();
    }
}

/** @brief 0x140706710 (read): the item says which weapon and which level, the second number whether the player takes it. */
static void SetWeaponLevel(ScriptCall& Call)
{
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Call.GetInt(0));
    const int32_t Level = WeaponMan::GetLevelOfItem(Call.GetInt(0));

    if (Weapon < 0 || Level < 0)
    {
        return;
    }

    GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon] = static_cast<int8_t>(Level);

    if (Call.GetInt(1) != 0 && Weapon == WeaponMan::GetChosen())
    {
        WeaponMan::GetInstance().Choose(Weapon);
    }
}

/** @brief 0x140706630 (read): in the hand, or put away. */
static void SetWeaponInHand(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetWeaponInHand(Call.GetInt(0) != 0);
    }
}

/** @brief 0x140706670 (read): the same, but only for somebody in the air. */
static void SetWeaponInHandInAir(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer(); pPlayer != nullptr && pPlayer->IsInAir())
    {
        pPlayer->SetWeaponInHand(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EDB60 (read). */
static void IsWeaponInHand(ScriptCall& Call)
{
    const ActorPlayable* const pPlayer = GetPlayer();
    Call.Answer(pPlayer != nullptr && pPlayer->HasWeaponInHand() ? 1 : 0);
}

/** @brief 0x1407066D0 (read). */
static void ShowWeapon(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetWeaponShown(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EFBB0 (read): whether the actions may draw it and put it away. */
static void SetMayDraw(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetMayDraw(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406EAC50 (read). */
static void GetWeapon(ScriptCall& Call) { Call.Answer(WeaponMan::GetChosen()); }

// ---- the head ---------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406FE4A0 (read). */
static void SetNeckActive(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetActive(player_neck_controller::Switch::Script, Call.GetInt(0) > 0, false);
    }
}

/** @brief 0x140700310 (read). */
static void ProhibitNeck(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetProhibitsNeck(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FE5A0 (read): a number, a place, and from how far away. */
static void AddNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->AddPoint(Call.GetInt(0), { Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) }, Call.GetFloat(4));
    }
}

/** @brief 0x1406E8DF0 (read). */
static void RemoveNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->RemovePoint(Call.GetInt(0));
    }
}

/** @brief 0x1406E5C10 (read). */
static void ClearNeckPoints(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->ClearPoints();
    }
}

/** @brief 0x1406FE4F0 (read). */
static void ForceNeckPoint(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetForcedPoint(tp::K_MATH::CVector{ Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
    }
}

/** @brief 0x1406F3360 (read). */
static void ReleaseNeckPoint(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetNeck()->SetForcedPoint(std::nullopt);
    }
}

// ---- the book ---------------------------------------------------------------------------------------------------------------------------

using snow::ActorWhiteBook;

static ActorWhiteBook* GetBook(void) noexcept { return snow::PlayableManager::GetInstance().GetBook(); }

/** @brief 0x1406E93C0 (read): it is there or not, whatever the player has, and whether that is to be seen. */
static void ForceBook(ScriptCall& Call)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        pBook->ForcePresence(Call.GetInt(0) != 0, Call.GetInt(1) != 0);
    }
}

/** @brief 0x1406F1C20 (read). */
static void StopForcingBook(ScriptCall& Call)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        pBook->ForcePresence(std::nullopt, Call.GetInt(0) != 0);
    }
}

/** @brief 0x1407068D0 (read): 0 left, 1 right, 2 above, or else whichever is nearer. */
static void SetSideOfBook(ScriptCall& Call)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        const auto Where = static_cast<uint32_t>(Call.GetInt(0));
        const bool IsSide = Where <= static_cast<uint32_t>(ActorWhiteBook::Side::Above);
        pBook->SetSide(IsSide ? static_cast<ActorWhiteBook::Side>(Where) : ActorWhiteBook::Side::Nearer);
    }
}

/** @brief 0x140706810 (read). */
static void KeepSideOfBook(ScriptCall& Call)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        pBook->SetKeepsSide(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1407068A0 (read). */
static void ReturnBook(ScriptCall&)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        pBook->ReturnToPlayer();
    }
}

/** @brief 0x140706930 (read): where a model of the book stands in the map, moved to where its middle is. */
static void LetBookAppearFromModel(ScriptCall& Call)
{
    static constexpr const char* kModel = "bookw010";
    static constexpr tp::K_MATH::CVector kMiddle = { 0.09f, -0.015f, 0.003f }; // 0x140AC4048, 0x140AF7530 and 0x140BA2DF4

    ActorWhiteBook* const pBook = GetBook();
    const auto* const pModel = dynamic_cast<const CActorModelBase*>(ScriptActors::GetInstance().Find(Call.GetInt(1)));

    if (pBook == nullptr || pModel == nullptr || pModel->GetModelName() != kModel)
    {
        return;
    }

    tp::K_MATH::CMatrix Place = pModel->GetMatrix();
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Place, kMiddle));
    pBook->AppearFrom(Place);
}

/** @brief 0x140706850 (read): the name of a set of places, or an empty one. */
static void ChooseSetOfBook(ScriptCall& Call)
{
    if (ActorWhiteBook* const pBook = GetBook())
    {
        pBook->ChooseSet(Call.GetText(0));
    }
}

/** @brief 0x140700350 (read): whether the player is at ease here. */
static void SetRelaxed(ScriptCall& Call)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetRelaxed(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1407019F0 (read): 1 to 3 for a map that is seen or played in another way, anything else for the usual one. */
static void SetShootingMode(ScriptCall& Call)
{
    static constexpr int32_t kLastMode = 3;

    const int32_t Mode = Call.GetInt(0);

    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->SetShootingMode(Mode > 0 && Mode <= kLastMode ? static_cast<uint8_t>(Mode) : 0);
    }
}

// ---- who goes along ---------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406FC830 (read). */
static void SetKaineMayJump(ScriptCall& Call)
{
    if (CActorPartner* const pKaine = CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine))
    {
        pKaine->SetMayJump(Call.GetInt(0) != 0);
    }
}

/** @brief 0x1406FEB50 (read). */
static void SetHeedsComputerWalls(ScriptCall& Call)
{
    CActorPartner::SetHeedsComputerWalls(Call.GetInt(0) != 0);
}

/** @brief 0x140703480 (read): whom, and the number of a place that the scripts watch, or -1. */
static void SetMoveArea(ScriptCall& Call)
{
    if (CActorPartner* const pPartner = ScriptActors::GetInstance().FindPartner(Call.GetInt(0)))
    {
        pPartner->SetMoveArea(Call.GetInt(1));
    }
    else if (auto* const pPerson = dynamic_cast<CActorVehicle*>(ScriptActors::GetInstance().FindUnique(Call.GetInt(0))))
    {
        pPerson->SetMoveArea(Call.GetInt(1));
    }
}

/** @brief 0x140706320 (read). */
static void SetVisible(ScriptCall& Call)
{
    if (CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0)))
    {
        pActor->SetShown(Call.GetInt(1) != 0);
    }
}

// ---- the heads of people ------------------------------------------------------------------------------------------------------------------

/** @brief 0x140703540 (read): a person, a place, and how fast the head turns there. */
static void LetPersonLook(ScriptCall& Call)
{
    if (CActorHumanNpc* const pPerson = ScriptActors::GetInstance().FindPerson(Call.GetInt(0)))
    {
        pPerson->GetHeadLook().LookAtPoint({ Call.GetFloat(1), Call.GetFloat(2), Call.GetFloat(3) }, Call.GetFloat(4));
    }
}

/** @brief 0x1406E8EE0 (read). */
static void StopPersonLooking(ScriptCall& Call)
{
    if (CActorHumanNpc* const pPerson = ScriptActors::GetInstance().FindPerson(Call.GetInt(0)))
    {
        pPerson->GetHeadLook().StopLookingAtPoint();
    }
}

// ---- the bones that swing ---------------------------------------------------------------------------------------------------------------

/** @brief 0x140703D60 (read): whose they are, and whether they come to rest before they are seen, with those of the weapon. */
static void ResetBones(ScriptCall& Call)
{
    const bool BeforeSeen = Call.GetInt(1) != 0;
    auto* const pActor = dynamic_cast<CActorModelBase*>(ScriptActors::GetInstance().FindUnique(Call.GetInt(0)));

    if (pActor == nullptr)
    {
        return;
    }

    pActor->GetPhysics().RequestReset(BeforeSeen);

    if (BeforeSeen)
    {
        WeaponMan::GetInstance().RequestReset(true);
    }
}

// ---- faces and gestures -----------------------------------------------------------------------------------------------------------------

/** @brief 0x1406FF500 (read): a look, and which of its two motions. */
static void SetFace(ScriptCall& Call)
{
    static constexpr float kFrames = 4.0f; // 0x140D4F0A8

    const int32_t Look = Call.GetInt(0);
    ActorPlayable* const pPlayer = GetPlayer();

    if (pPlayer != nullptr && Look >= 0 && Look < static_cast<int32_t>(snow::FaceSpec::kLooks))
    {
        pPlayer->GetFace().Ask(snow::ActorFace::Asker::Script, static_cast<snow::ActorFace::Look>(Look), { kFrames, Call.GetInt(1) });
    }
}

/** @brief 0x1406F3400 (read). */
static void ResetFace(ScriptCall&)
{
    if (ActorPlayable* const pPlayer = GetPlayer())
    {
        pPlayer->GetFace().Forget(snow::ActorFace::Asker::Script);
    }
}

/** @brief 0x140706250 (read): the player's mouth moves without a talk; a companion goes on with their motion while they talk. */
static void FixTalkMotion(ScriptCall& Call)
{
    static constexpr float kFrames = 8.0f; // 0x140ACE434

    CActor* const pActor = ScriptActors::GetInstance().FindUnique(Call.GetInt(0));
    const bool IsOn = Call.GetInt(1) != 0;

    if (auto* const pPlayer = dynamic_cast<ActorPlayable*>(pActor))
    {
        snow::ActorFace& Face = pPlayer->GetFace();
        IsOn ? Face.Speak(snow::ActorFace::Reason::Script, kFrames) : Face.FallSilent(snow::ActorFace::Reason::Script, kFrames);
    }
    else if (auto* const pPartner = dynamic_cast<CActorPartner*>(pActor))
    {
        pPartner->SetKeepsMotionInTalks(IsOn);
    }
}

/** @brief 0x140700A30, 0x1407009D0, 0x1407009A0 and 0x140700A00 (read). */
template <TalkGestures::Who Which>
static void ForbidGestures(ScriptCall& Call)
{
    TalkGestures::Forbid(Which, Call.GetInt(0) != 0);
}

static constexpr ScriptCommand kCompanionCommands[] = {
    { "_SetPlayerFacialMotion", &SetFace },
    { "_ResetPlayerFacialMotion", &ResetFace },
    { "_SetUniqueActorTalkMotionFixed", &FixTalkMotion },
    { "_SetProhibitionTalkMotion", &ForbidGestures<TalkGestures::Who::Everybody> },
    { "_SetProhibitionPlayerTalkMotion", &ForbidGestures<TalkGestures::Who::Player> },
    { "_SetProhibitionKaineTalkMotion", &ForbidGestures<TalkGestures::Who::Kaine> },
    { "_SetProhibitionSnowTalkMotion", &ForbidGestures<TalkGestures::Who::Snow> },

    { "_GetEquipWeaponId", &GetWeapon },
    { "_IsWeaponAppear", &IsWeaponInHand },
    { "_PlayerWeaponAppearActionEnable", &SetMayDraw },
    { "_SetPlayerWeapon", &SetWeapon },
    { "_SetPlayerWeaponWithLoad", &SetWeapon },
    { "_SetWeaponAppear", &SetWeaponInHand },
    { "_SetWeaponAppearInAir", &SetWeaponInHandInAir },
    { "_SetWeaponDraw", &ShowWeapon },
    { "_SetWeaponLevel", &SetWeaponLevel },

    { "_ClearNeckRotateTargetPoint", &ClearNeckPoints },
    { "_EraseNeckRotateTargetPoint", &RemoveNeckPoint },
    { "_ResetNeckRotateForcePoint", &ReleaseNeckPoint },
    { "_SetNeckRotateActive", &SetNeckActive },
    { "_SetNeckRotateForcePoint", &ForceNeckPoint },
    { "_SetNeckRotateTargetPoint", &AddNeckPoint },
    { "_SetPlayerProhibitNeckControl", &ProhibitNeck },

    { "_SetKaineEnableJump", &SetKaineMayJump },
    { "_SetPartnerCheckAICollision", &SetHeedsComputerWalls },
    { "_SetUniqueActorMoveArea", &SetMoveArea },
    { "_SetUniqueActorVisible", &SetVisible },

    { "_EraseUniqueActorTargetPoint", &StopPersonLooking },
    { "_SetUniqueActorNeckRotateTargetPoint", &LetPersonLook },
    { "_SetUniqueActorResetPhysicalBone", &ResetBones },

    { "_ForceActivateMagicBookModel", &ForceBook },
    { "_ResetActivateMagicBookModel", &StopForcingBook },
    { "_SetPlayerRelaxMode", &SetRelaxed },
    { "_SetShootingMode", &SetShootingMode },
    { "_SetWhiteBookChangeLocationDisable", &KeepSideOfBook },
    { "_SetWhiteBookChaseControlParam", &ChooseSetOfBook },
    { "_SetWhiteBookDefaultMode", &ReturnBook },
    { "_SetWhiteBookLocation", &SetSideOfBook },
    { "_SetWhiteBookNextVisibleParam", &LetBookAppearFromModel },
};

std::span<const ScriptCommand> GetCompanionCommands(void) noexcept { return kCompanionCommands; }
