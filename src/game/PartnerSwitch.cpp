#include "game/PartnerSwitch.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/BuddyTurn.h"
#include "game/CActorPartner.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CPlayerParam.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/CTalkWindow.h"
#include "game/CollisionWorld.h"
#include "game/CompanionMan.h"
#include "game/ScriptPathScenes.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr const char* kKaine = "kaineE";
static constexpr size_t kKaineWardrobe = 2; // of CScriptMan::Settings::m_Clothes
static constexpr int32_t kKaineNumbers = 1; // of CPlayerParam::Get: those that the save has for her while she goes along

PartnerSwitch& PartnerSwitch::GetInstance(void)
{
    static PartnerSwitch s_Instance;

    return s_Instance;
}

/** @brief Whether the story has everybody, or one of these, in its hands. */
static bool IsStoryBusy(void)
{
    return CEventMan::GetInstance().IsRunning() || ScriptPathScenes::GetInstance().IsRunning() || CTalkWindow::GetInstance().IsOpen();
}

void PartnerSwitch::Load(void)
{
    if (m_Packs.m_Model)
    {
        return;
    }

    m_Packs = PlayableManager::GetInstance().LoadPacks(kKaine, CScriptMan::GetInstance().GetSettings().m_Clothes[kKaineWardrobe]);
    m_Weapons.LoadFiles();
}

/** @brief Whether she is there to be played; makes her when the files have come. */
bool PartnerSwitch::Prepare(void)
{
    if (m_Other != nullptr)
    {
        return true;
    }

    if (!m_Packs.m_Model || m_Packs.IsLoading() || m_Weapons.AreFilesLoading() || m_Weapons.IsLoading())
    {
        return false;
    }

    m_Weapons.Load();

    if (m_Weapons.IsLoading())
    {
        return false;
    }

    m_Other = PlayableManager::GetInstance().MakeActor(m_Packs, m_Weapons, CPlayerParam::Get(kKaineNumbers));

    if (m_Other != nullptr)
    {
        m_Other->SetShown(false);
        GiveLevel();
    }

    return m_Other != nullptr;
}

/** @brief There is one level for both, that of the save: she has it, too, and all of her life when it is a new one. */
void PartnerSwitch::GiveLevel(void) const noexcept
{
    CPlayerParam& Hers = CPlayerParam::Get(kKaineNumbers);
    const int32_t Level = CPlayerParam::Get(0).GetLevel();

    if (Hers.GetLevel() != Level || Hers.GetLife() <= 0)
    {
        Hers.SetLevel(Level, true, true);
        Hers.SetLife(Hers.GetMaxLife());
    }
}

bool PartnerSwitch::CanLeave(const ActorPlayable& Who) const noexcept
{
    return Who.IsAlive() && Who.AreHandsFree() && Who.HasFreeHands() && !Who.IsStatusReserved() && !Who.IsInAir() && !Who.IsOnLadder();
}

void PartnerSwitch::Update(float Seconds)
{
    PlayableManager& Players = PlayableManager::GetInstance();
    const ActorPlayable* const pPlayed = Players.GetPlayer();
    const bool WasAsked = m_WishSeconds > 0.0f;
    const CActorPartner* const pKaine = CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine);
    const bool IsWithPlayer = pKaine != nullptr && CompanionMan::GetInstance().IsPresent(CompanionMan::Who::Kaine);

    if (pPlayed == nullptr)
    {
        return;
    }

    if (m_bIsSwitched || !IsWithPlayer || m_Other != nullptr)
    {
        m_WishSeconds = std::max(m_WishSeconds - Seconds, 0.0f);
    }

    if (m_bIsSwitched)
    {
        if (IsStoryBusy() || !IsWithPlayer || pPlayed->IsLedByScript() || pPlayed->IsStatusReserved())
        {
            // Who stands near by is not moved: only the camera goes over.
            TakePlayer(!IsWithPlayer || !m_Other->IsAlive() || m_Other->IsInAir() || !AreTogether(*pPlayed, *m_Other));
            m_bGoesBack = IsWithPlayer;
            m_QuietSeconds = 0.0f;
        }
        else if (WasAsked && CanLeave(*pPlayed))
        {
            TakePlayer(false);
        }
        else
        {
            GiveLevel();
        }

        return;
    }

    // In her own part of the story she is the player.
    if (!IsWithPlayer || pPlayed->GetPlayerNumber() == PlayerSeed::kKaine)
    {
        m_bGoesBack = m_bGoesBack && IsStoryBusy();
        return;
    }

    static constexpr float kQuiet = 0.4f; // from one talk to the next it may be a few frames

    Load();

    const bool IsKaineFree = !pKaine->IsLedByScript() && !pKaine->IsInAir() && pKaine->GetState() != CActorPartner::State::Down;
    const bool IsFree = Prepare() && IsKaineFree && CanLeave(*pPlayed) && !IsStoryBusy() && CScriptMan::GetInstance().GetPause() == 0;
    m_QuietSeconds = IsFree ? m_QuietSeconds + Seconds : 0.0f;

    if ((IsFree && WasAsked) || (m_bGoesBack && m_QuietSeconds > kQuiet))
    {
        TakeKaine();
    }
}

/** @brief Stands at a place as if it had always been there. */
static void PutAt(ActorPlayable& Who, const CMatrix& Place)
{
    Who.PlaceAt(Place, true);
    Who.ResetStatus();
    Who.SetShown(true);
    Who.GetPhysics().RequestReset(true);
    Who.GetWeapons().RequestReset(true);
}

/** @brief Near enough for a talk that begins with the one to go on with the other, and nothing between them. */
bool PartnerSwitch::AreTogether(const CActor& One, const CActor& Other) const noexcept
{
    static constexpr float kNear = 8.0f; // metres
    static constexpr float kHigher = 2.0f;
    const CVector Way = Other.GetPosition() - One.GetPosition();

    return std::hypot(Way.m_X, Way.m_Z) < kNear && std::fabs(Way.m_Y) < kHigher &&
           !CollisionWorld::GetInstance().CheckLine(One.GetWaist(), Other.GetWaist(), One.GetWallGroups()).m_bHit;
}

void PartnerSwitch::TakeKaine(void)
{
    PlayableManager& Players = PlayableManager::GetInstance();
    const CMatrix Hers = CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine)->GetMatrix();
    const CMatrix His = Players.GetPlayer()->GetMatrix();

    // After a scene she may be left behind somewhere: then they change places, and what the player sees goes on where it was.
    const bool StaysThere = AreTogether(*Players.GetPlayer(), *CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine));

    GiveLevel();
    PutAt(*m_Other, StaysThere ? Hers : His);

    if (!StaysThere)
    {
        PutAt(*Players.GetPlayer(), Hers);
    }

    m_Other->TakeRulesOf(*Players.GetPlayer());
    m_Other->SetInput({}, 0.0f);

    m_Other = Players.Exchange(std::move(m_Other));
    m_Other->SetBuddy(true);
    m_Other->Unlock();
    m_bIsSwitched = true;
    m_bGoesBack = false;
    m_WishSeconds = 0.0f;
    m_bFollows = false;
    m_Seconds = 0.0f;

    CPlayerParam::SetPlayed(kKaineNumbers);
    CompanionMan::GetInstance().SetKainePlayed(true);
    CSnowCamera::GetInstance().ChangeTo(*Players.GetPlayer(), false);
    capgras::Log("the hands move Kaine now, and the player goes along");
}

void PartnerSwitch::TakePlayer(bool InHerPlace)
{
    PlayableManager& Players = PlayableManager::GetInstance();
    const CMatrix Place = Players.GetPlayer()->GetMatrix();

    m_Other = Players.Exchange(std::move(m_Other));
    m_bIsSwitched = false;
    m_WishSeconds = 0.0f;

    ActorPlayable& Player = *Players.GetPlayer();
    Player.SetBuddy(false);
    Player.TakeRulesOf(*m_Other);
    Player.SetInput({}, 0.0f);
    m_Other->SetShown(false);

    if (InHerPlace)
    {
        PutAt(Player, Place);
    }

    CPlayerParam::SetPlayed(0);
    CompanionMan::GetInstance().SetKainePlayed(false);

    if (CActorPartner* const pKaine = CompanionMan::GetInstance().Find(CompanionMan::Who::Kaine))
    {
        pKaine->Accompany(Player);

        if (InHerPlace)
        {
            pKaine->AppearNearPlayer();
        }
        else
        {
            pKaine->PlaceAt(Place, true);
        }
    }

    // What a script has begun with her goes on with him.
    if (m_Other->IsLedByScript())
    {
        Player.DoForScript(m_Other->GetScriptAction());
    }

    m_Other->ResetStatus();
    CSnowCamera::GetInstance().ChangeTo(Player, Player.GetPlayerNumber() == PlayerSeed::kBoy);
    capgras::Log("the player is played again%s", InHerPlace ? ", where Kaine was" : "");
}

void PartnerSwitch::Return(void)
{
    if (m_bIsSwitched)
    {
        TakePlayer(true);
        m_bGoesBack = true;
        m_QuietSeconds = 0.0f;
    }
}

std::optional<CVector> PartnerSwitch::FindEnemy(const ActorPlayable& Buddy) const
{
    static constexpr float kFromPlayer = 15.0f; // metres: he does not run off
    static constexpr float kFromBuddy = 12.0f;
    static constexpr float kHigher = 3.0f;

    const CVector Played = PlayableManager::GetInstance().GetPlayer()->GetPosition();
    std::optional<CVector> Nearest;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & CActor::Kind_Enemy) == 0 || !Actor->IsAlive() || !Actor->IsActive() || !Actor->IsShown())
        {
            continue;
        }

        const CVector Way = Actor->GetPosition() - Buddy.GetPosition();
        const float Distance = tp::K_MATH::GetLength(Way);

        if (Distance < kFromBuddy && std::fabs(Way.m_Y) < kHigher &&
            tp::K_MATH::GetLength(Actor->GetPosition() - Played) < kFromPlayer &&
            (!Nearest || Distance < tp::K_MATH::GetLength(*Nearest)))
        {
            Nearest = Way;
        }
    }

    return Nearest;
}

PlayerInput PartnerSwitch::Think(const ActorPlayable& Buddy, float Seconds)
{
    static constexpr float kBlowReach = 2.0f;
    static constexpr float kBlowSeconds = 0.45f; // from one press of the button to the next
    static constexpr float kPressSeconds = 0.1f;
    static constexpr float kHeavyEvery = 5.0f; // blows
    static constexpr float kStartsAt = 4.5f;   // metres behind whoever is played
    static constexpr float kStopsAt = 2.5f;
    static constexpr float kRunsAt = 6.0f;
    static constexpr float kWalk = 0.5f; // of the stick

    const CMatrix& Camera = CameraManager::GetInstance().GetMatrix();
    PlayerInput Hands;

    if (const std::optional<CVector> Enemy = FindEnemy(Buddy))
    {
        if (std::hypot(Enemy->m_X, Enemy->m_Z) > kBlowReach)
        {
            Hands.m_Move = FindStick(Camera, m_Chase.GetWay(Buddy.GetPosition(), *Enemy, Seconds));
            Hands.m_bJumpPressed = m_Chase.Jumps();
            Hands.m_bJumpHeld = m_Chase.Jumps();
        }
        else if (std::fmod(m_Seconds, kBlowSeconds) < kPressSeconds)
        {
            const bool IsHeavy = std::fmod(std::floor(m_Seconds / kBlowSeconds), kHeavyEvery) == 0.0f;
            Hands.m_FightHeld = static_cast<uint8_t>(1u << static_cast<uint32_t>(IsHeavy ? FightButton::Heavy : FightButton::Light));
        }

        return Hands;
    }

    const CVector Way = PlayableManager::GetInstance().GetPlayer()->GetPosition() - Buddy.GetPosition();
    const float Distance = std::hypot(Way.m_X, Way.m_Z);
    m_bFollows = Distance > (m_bFollows ? kStopsAt : kStartsAt);

    if (m_bFollows)
    {
        const float Out = Distance > kRunsAt ? 1.0f : kWalk;
        const StickInput Stick = FindStick(Camera, m_Chase.GetWay(Buddy.GetPosition(), Way, Seconds));
        Hands.m_Move = { Stick.m_X * Out, Stick.m_Y * Out };
        Hands.m_bJumpPressed = m_Chase.Jumps();
        Hands.m_bJumpHeld = m_Chase.Jumps();
    }

    return Hands;
}

/** @brief Who is too far away, or below, or does not get on, is with the other one again. */
void PartnerSwitch::BringBack(ActorPlayable& Buddy) const
{
    static constexpr float kTooFar = 30.0f;
    static constexpr float kTooDeep = 10.0f;
    static constexpr int32_t kJumpsInVain = 4;
    static constexpr float kBehind = 1.5f;
    static constexpr float kStep = 1.0f; // that the floor there may be higher or lower

    const ActorPlayable& Played = *PlayableManager::GetInstance().GetPlayer();
    const CVector Way = Played.GetPosition() - Buddy.GetPosition();

    const bool IsNear = std::hypot(Way.m_X, Way.m_Z) < kTooFar && std::fabs(Way.m_Y) < kTooDeep;

    if (Played.IsInAir() || (IsNear && m_Chase.GetJumpCount() < kJumpsInVain))
    {
        return;
    }

    CMatrix Place = Played.GetMatrix();
    const CVector Behind = Place.GetColumn(tp::K_MATH::kForwardColumn) * -kBehind;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Played.GetPosition() + Behind);
    PutAt(Buddy, Place);

    if (std::fabs(Buddy.GetPosition().m_Y - Played.GetPosition().m_Y) > kStep)
    {
        PutAt(Buddy, Played.GetMatrix());
    }
}

void PartnerSwitch::UpdateBuddy(float Seconds)
{
    ActorPlayable* const pBuddy = GetBuddy();

    if (pBuddy == nullptr || PlayableManager::GetInstance().GetPlayer() == nullptr)
    {
        return;
    }

    const BuddyTurn Turn;
    WeaponMan& Weapons = pBuddy->GetWeapons();
    const float Own = Seconds * pBuddy->GetSpeed();
    m_Seconds += Seconds;

    BringBack(*pBuddy);
    pBuddy->SetInput(Think(*pBuddy, Seconds), Seconds);
    pBuddy->PrepareExecute(Own);
    pBuddy->Execute(Own);
    Weapons.PrepareExecute(Seconds);
    Weapons.Execute(Seconds);
    pBuddy->UpdateModel(Own);
    pBuddy->LastUpdate(Own);
    Weapons.Place(pBuddy->GetWeaponPlace(), pBuddy->IsShown() && pBuddy->IsWeaponShown());
    Weapons.UpdateModel(Seconds, pBuddy->GetDither());
    pBuddy->UpdateEffects();
    pBuddy->UpdateSound();
}

void PartnerSwitch::Draw(void)
{
    if (ActorPlayable* const pBuddy = GetBuddy(); pBuddy != nullptr && pBuddy->IsShown())
    {
        pBuddy->Draw();
        pBuddy->GetWeapons().Draw();
    }
}

void PartnerSwitch::EndMap(void) noexcept
{
    if (m_bIsSwitched)
    {
        m_Other = PlayableManager::GetInstance().Exchange(std::move(m_Other));
        m_bIsSwitched = false;
        m_bGoesBack = true; // in the next map, if she is there, too
        CompanionMan::GetInstance().SetKainePlayed(false);
    }

    CPlayerParam::SetPlayed(0);
    m_Other.reset();
    m_WishSeconds = 0.0f;
    m_Chase = {};
}

void PartnerSwitch::Finalize(void) noexcept
{
    EndMap();
    m_bGoesBack = false;
    m_Packs = {};
    m_Weapons.Finalize();
}

} // namespace snow
