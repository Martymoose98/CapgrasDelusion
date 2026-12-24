#include "game/ActorPlayable.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <numbers>
#include <span>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorWhiteBook.h"
#include "game/CActorBox.h"
#include "game/CActorDoor.h"
#include "game/CCamera.h"
#include "game/CGameTask.h"
#include "game/CPlayerParam.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/DamageInfo.h"
#include "game/GameProgress.h"
#include "game/Ladders.h"
#include "game/PartPlace.h"
#include "game/PhysicsBoneManager.h"
#include "game/PlayableManager.h"
#include "game/PlayerSpec.h"
#include "game/ScriptWallLights.h"
#include "game/ScriptCallbacks.h"
#include "game/StateActionBoxMove.h"
#include "game/StateActionDamage.h"
#include "game/StateActionDrawn.h"
#include "game/StateActionCutScene.h"
#include "game/StateActionEvent.h"
#include "game/StateActionLadder.h"
#include "game/StateActionMove.h"
#include "game/StateActionOpenDoor.h"
#include "game/StateActionStripping.h"
#include "game/StateActionTalk.h"
#include "game/TalkGestures.h"
#include "game/StatusSpec.h"
#include "game/WeaponMan.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr uint32_t kEverything = ~0u; // of Forbidden
static constexpr const char* kSides[] = { "f", "b", "l", "r" };

ActorPlayable::ActorPlayable(void) : m_pWeapons(&WeaponMan::GetInstance()), m_pNumbers(&CPlayerParam::Get(0))
{
    static constexpr float kKilograms = 70.0f; // in 0x1406CC840

    SetKind(Kind_Player);
    m_Weight = kKilograms;
}

void ActorPlayable::SetBelongings(WeaponMan& Weapons, CPlayerParam& Numbers) noexcept
{
    m_pWeapons = &Weapons;
    m_pNumbers = &Numbers;
}

void ActorPlayable::TakeRulesOf(const ActorPlayable& Other) noexcept
{
    m_ActionMode = Other.m_ActionMode;
    m_bGoesAlongPicture = Other.m_bGoesAlongPicture;
    m_bIsRelaxed = Other.m_bIsRelaxed;
    m_ShootingMode = Other.m_ShootingMode;
    m_bLooksDownWithShots = Other.m_bLooksDownWithShots;
    m_ForbiddenByScript = Other.m_ForbiddenByScript;
    m_bMayDraw = Other.m_bMayDraw;
    m_bShowsWeapon = Other.m_bShowsWeapon;
    m_bProhibitsNeck = Other.m_bProhibitsNeck;
    m_bIsForcedToStay = Other.m_bIsForcedToStay;
}

void ActorPlayable::SetSeed(const PlayerSeed& Seed)
{
    m_PlayerNumber = Seed.m_Number;
    GetMotionWork().CollectNames();
    m_WaistOffset = { 0.0f, GetRunnerSpec().m_WaistHeight, 0.0f };
    m_HeadBone = FindBone("HEAD");
    m_Neck.SetSpec(&GetRunnerSpec().m_Neck);
    m_Neck.Reset(true);
    m_Collar.SetUp(GetMotion());
    GetPhysics().SetMotionShare(FindBone("RightSheathe"), 1.0f, 0.0f); // until the first action lets it swing
    OnWeaponChange();
    capgras::NotBuilt(0x1406C40A0, "feet that find the ground");
}

uint32_t ActorPlayable::GetTargets(void) const noexcept
{
    const uint32_t Ours = PlayableManager::GetInstance().DoesStrikeAll() ? Kind_Person : 0u;

    return Kind_Unknown001 | Kind_Enemy | Kind_Unknown800 | Ours;
}

bool ActorPlayable::IsHelpless(void) const noexcept
{
    const auto* const pDamage = dynamic_cast<const StateActionDamage*>(GetState());

    return pDamage != nullptr && pDamage->IsDown();
}

bool ActorPlayable::IsStriking(void) const noexcept
{
    const Wish Does = GetCurrentWish();

    return Does >= Wish::Light && Does <= Wish::KaineDash;
}

std::optional<LookTarget> ActorPlayable::GetLockedTarget(void) const noexcept
{
    const TargetFinder::Target* const pBest = m_Targets.IsLocked() ? m_Targets.GetBest() : nullptr;

    return pBest != nullptr ? std::optional(LookTarget{ pBest->m_Actor, pBest->m_Ball }) : std::nullopt;
}

void ActorPlayable::SetParts(const PlayerParts* pOfClothes, const PlayerParts* pCommon) noexcept
{
    m_pPartsOfClothes = pOfClothes;
    m_pParts = pCommon;
}

/** @brief 0x1406B9110 (read). */
const PlayerPart* ActorPlayable::FindPart(int32_t Number) const noexcept
{
    for (const PlayerParts* const pParts : { m_pPartsOfClothes, m_pParts })
    {
        if (pParts == nullptr)
        {
            continue;
        }

        const std::span<const PlayerPart> Parts(pParts->m_Parts.Get(), static_cast<size_t>(pParts->m_Count));
        const auto Found = std::find_if(Parts.begin(), Parts.end(), [Number](const PlayerPart& Next) { return Next.m_Number == Number; });

        if (Found != Parts.end())
        {
            return &*Found;
        }
    }

    return nullptr;
}

CMatrix ActorPlayable::GetPartPlace(int32_t Number) const noexcept
{
    const PlayerPart* const pPart = FindPart(Number);

    if (pPart == nullptr)
    {
        return GetMatrix();
    }

    const CActorModelBase* pOwner = this;

    if (pPart->m_Owner == PlayerPart::Owner::Weapon)
    {
        pOwner = m_pWeapons->GetCurrent();
    }
    else if (pPart->m_Owner == PlayerPart::Owner::Book)
    {
        pOwner = PlayableManager::GetInstance().GetBook();
    }

    pOwner = pOwner != nullptr ? pOwner : this;
    CMatrix Place = pOwner->GetMatrix();

    if (const char* const pBone = pPart->m_Bone.Get(); pBone != nullptr && *pBone != '\0')
    {
        const CMatrix Bone = pOwner->GetBonePlace(pOwner->FindBone(pBone));

        if (pPart->m_bUpright != 0)
        {
            Place.SetColumn(tp::K_MATH::kTranslationColumn, Bone.GetColumn(tp::K_MATH::kTranslationColumn));
        }
        else
        {
            Place = Bone;
        }
    }

    return GetPlaceOfPart(Place, *pPart);
}

void ActorPlayable::SetWeaponBones(const char* InHand, const char* Away)
{
    m_WeaponBones = { InHand != nullptr ? InHand : "", Away != nullptr ? Away : "" };
}

int32_t ActorPlayable::HandleMessage(const ActorMessage& Message)
{
    switch (Message.m_Number)
    {
    case ActorMessage::kKilled:
        if (Message.m_pFrom != nullptr)
        {
            TakeReward(*Message.m_pFrom, Message.m_Value == 1);
        }

        return 1;

    case ActorMessage::kPersonTalks:
        if (IsInAir() || (IsStatusReserved() && !IsLedByScript()))
        {
            return Message.m_Value == 0 ? 1 : 0;
        }

        if (Message.m_Value == 0)
        {
            BeginTalk(Message.m_pFrom);
        }

        return 0;

    case ActorMessage::kTalkBegins:
        BeginTalk(nullptr);

        return 0;

    case ActorMessage::kTalksWith:
        TalkWith(Message.m_pFrom, Message.m_Value == 0);

        return 1;

    case ActorMessage::kTalkIsOver:
        m_Neck.SetPartner(nullptr);
        StopTalking(true);

        return 1;

    case ActorMessage::kVoiceEnds:
        StopTalking(false);

        return 1;

    case ActorMessage::kTalkEnds:
    case ActorMessage::kPersonIsDone:
        m_Neck.SetPartner(nullptr);
        EndTalk();

        return 1;

    case ActorMessage::kOpensDoor:
        if (const auto* const pDoor = dynamic_cast<const CActorDoor*>(Message.m_pFrom); pDoor != nullptr && CanBeginSpecial())
        {
            RequestState(std::make_unique<StateActionOpenDoor>(*this, *pDoor));

            return 1;
        }

        return 0;

    // 0x1406C52BE (read): how many of them go into the bag.
    case ActorMessage::kTakesItem:
        return IsAlive() && GameProgress::GetInstance().AddItem(Message.m_Value, Message.m_Count) > 0 ? 1 : 0;

    case ActorMessage::kHoldsBox:
        if (const auto* const pBox = dynamic_cast<const CActorBox*>(Message.m_pFrom); pBox != nullptr && CanBeginSpecial())
        {
            if (const std::optional<CMatrix> Stand = pBox->FindStand(*this))
            {
                RequestState(std::make_unique<StateActionBoxMove>(*this, *pBox, *Stand));

                return 1;
            }
        }

        return 0;

    case ActorMessage::kStripsAnimal:
        if (Message.m_pFrom != nullptr && CanBeginSpecial())
        {
            RequestState(std::make_unique<StateActionStripping>(*this, *Message.m_pFrom));

            return 1;
        }

        return 0;

    default:
        return ActorActionBody::HandleMessage(Message);
    }
}

// ---- A talk ------------------------------------------------------------------------------------------------------------------------

static constexpr float kFramesOfLips = 4.0f; // 0x140D4F0A8

/** @brief Whether a script leads the player, or has only just let go of them: then its state decides when the talk begins. */
bool ActorPlayable::IsInScriptState(void) const noexcept
{
    return IsLedByScript() || m_WaitingAction || dynamic_cast<const StateActionEvent*>(GetState()) != nullptr;
}

void ActorPlayable::RememberTalk(ScriptAction::Talk How, const CActor* pPartner) noexcept
{
    const auto Remember = [&](ScriptAction& Action)
    {
        Action.m_Talk = How;
        Action.m_TalkPartner = pPartner != nullptr ? pPartner->GetHandle() : CActor::Handle();
    };

    Remember(m_ScriptAction);

    if (m_WaitingAction)
    {
        Remember(*m_WaitingAction);
    }
}

void ActorPlayable::BeginTalk(CActor* pPartner)
{
    if (auto* const pTalk = dynamic_cast<StateActionTalk*>(GetState()))
    {
        // Ours: one talk after the other. Retail begins the state anew, with the same action.
        pTalk->GoOn();
    }
    else if (IsInScriptState())
    {
        RememberTalk(ScriptAction::Talk::Listens, pPartner);
    }
    else if (IsAlive())
    {
        RequestState(std::make_unique<StateActionTalk>(*this, pPartner != nullptr ? pPartner->GetHandle() : CActor::Handle()));
    }
}

/** @brief The messages 0x27, 0x28 and 0x4C of 0x1406C4E60 (read). */
void ActorPlayable::TalkWith(CActor* pPartner, bool Speaks)
{
    m_Neck.SetPartner(pPartner);

    if (IsInScriptState())
    {
        RememberTalk(Speaks ? ScriptAction::Talk::Speaks : ScriptAction::Talk::Listens, pPartner);
    }

    if (!Speaks)
    {
        return;
    }

    GetFace().Speak(ActorFace::Reason::Talk, kFramesOfLips);

    if (StateActionTalk* const pTalk = FindTalk())
    {
        TalkGestures::AreForbidden(TalkGestures::Who::Player) ? pTalk->Listen(IsLedByScript()) : pTalk->Speak(false);
    }
}

void ActorPlayable::StopTalking(bool IsLastWord)
{
    GetFace().FallSilent(ActorFace::Reason::Talk, kFramesOfLips);

    if (IsInScriptState())
    {
        RememberTalk(ScriptAction::Talk::Listens, IsLastWord ? nullptr : CActor::Find(m_ScriptAction.m_TalkPartner));
    }

    if (StateActionTalk* const pTalk = FindTalk())
    {
        pTalk->Listen(IsLastWord && IsLedByScript());
    }
}

void ActorPlayable::EndTalk(void) noexcept
{
    RememberTalk(ScriptAction::Talk::None, nullptr);

    if (StateActionTalk* const pTalk = FindTalk())
    {
        pTalk->Finish();
    }
}

const CActor* ActorPlayable::GetTalkPartner(void) const noexcept
{
    const auto* const pTalk = dynamic_cast<const StateActionTalk*>(GetState());

    return pTalk != nullptr ? CActor::Find(pTalk->GetPartner()) : nullptr;
}

StateActionTalk* ActorPlayable::FindTalk(void) const noexcept
{
    StateActionBase* const pNext = GetNextState();

    return dynamic_cast<StateActionTalk*>(pNext != nullptr ? pNext : GetState());
}

int32_t ActorPlayable::GetNoise(void) const noexcept
{
    static constexpr int32_t kGoes = 1;
    static constexpr int32_t kRuns = 2;
    static constexpr int32_t kFights = 3;

    const Wish Does = GetCurrentWish();
    const MoveMode Mode = GetController().m_Mode;

    if ((Does >= Wish::Light && Does <= Wish::Finisher) || (Does >= Wish::FirstMagic && Does <= Wish::LastMagic))
    {
        return kFights;
    }

    if (IsInAir() || Mode == MoveMode::Run)
    {
        return kRuns;
    }

    return Mode != MoveMode::Stand ? kGoes : 0;
}

/** @brief The bone that an action wants for the weapon, or else the part of the player. The start of 0x1406BBF20 (read). */
CMatrix ActorPlayable::GetWeaponBase(void) const noexcept
{
    if (!m_WeaponBones)
    {
        return GetPartPlace(m_bHasWeaponInHand ? PlayerPart::Number_Hand : PlayerPart::Number_Sheathe);
    }

    const std::string& Bone = (*m_WeaponBones)[m_bHasWeaponInHand ? 0 : 1];

    return Bone.empty() ? GetMatrix() : GetBonePlace(FindBone(Bone.c_str()));
}

CVector ActorPlayable::GetSoundPlace(command::SoundSource Source) const noexcept
{
    return Source == command::SoundSource::Weapon ? GetWeaponPlace().GetColumn(tp::K_MATH::kTranslationColumn)
                                                  : ActorActionBody::GetSoundPlace(Source);
}

CMatrix ActorPlayable::GetWeaponPlace(void) const noexcept
{
    CMatrix Place = GetWeaponBase();

    // 0x1406BC8E0. Not built: how it follows the back in the clothes of the android, while doors are pulled or pushed open (0x1406C4430).
    if (const WeaponSpec* const pSpec = m_pWeapons->FindSpec(m_pWeapons->GetCarried()))
    {
        const bool IsBoy = m_PlayerNumber == PlayerSeed::kBoy;
        const WeaponSpec::Offset& Offset =
            m_bHasWeaponInHand ? (IsBoy ? pSpec->m_InBoysHand : pSpec->m_InHand) : (IsBoy ? pSpec->m_OnBoysBack : pSpec->m_OnBack);
        const CVector Grip = { Offset.m_Place[0], Offset.m_Place[1], Offset.m_Place[2] };
        Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Place, Grip));
    }

    return m_WeaponWay.IsGoing() ? BlendPlaces(m_WeaponFrom, Place, m_WeaponWay.Get()) : Place;
}

CMatrix ActorPlayable::GetWeaponPlaceOn(const CActorModelBase& Other, bool IsInHand, bool GoesOver) const noexcept
{
    /** @brief From the place on the model of a scene to that on the player's own, by the numbers of the players: 0x141300340. */
    struct WayOver
    {
        CVector m_Angles; // about y first
        CVector m_Place;
    };

    static constexpr uint8_t kThird = 3;
    static const WayOver kOfBoy = { { -0.027648f, 0.00806f, -0.051644f }, { -0.262427f, 0.089454f, -0.028694f } };
    static const WayOver kOfThird = { { -0.027593f, 0.008053f, -0.051611f }, { -0.262426f, 0.089443f, -0.028687f } };
    static const WayOver kOfOthers = { { 0.00449f, 0.201056f, -0.128466f }, { -0.289738f, 0.067072f, 0.004025f } };

    const int32_t Number = IsInHand ? PlayerPart::Number_Hand : PlayerPart::Number_Sheathe;
    const WeaponSpec* const pSpec = m_pWeapons->FindSpec(m_pWeapons->GetCarried());
    const bool IsBoy = m_PlayerNumber == PlayerSeed::kBoy;
    CMatrix Place = Other.GetPartPlace(Number);

    const auto Move = [&Place](const float (&Offset)[3])
    { Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Place, { Offset[0], Offset[1], Offset[2] })); };

    if (!GoesOver)
    {
        if (pSpec != nullptr && !IsInHand)
        {
            Move((IsBoy ? pSpec->m_OnBoysBackInScene : pSpec->m_OnBackInScene).m_Place);
        }

        return Place;
    }

    if (pSpec != nullptr && !IsInHand)
    {
        const WayOver& Over = IsBoy ? kOfBoy : m_PlayerNumber == kThird ? kOfThird : kOfOthers;
        Place = Place * tp::K_MATH::MakeTransform(Over.m_Place, tp::K_MATH::MakeRotationYxz(Over.m_Angles), 1.0f);
    }

    if (const PlayerPart* const pPart = FindPart(Number))
    {
        Move(pPart->m_Offset);
    }

    if (pSpec != nullptr)
    {
        Move((IsInHand ? (IsBoy ? pSpec->m_InBoysHand : pSpec->m_InHand) : (IsBoy ? pSpec->m_OnBoysBack : pSpec->m_OnBack)).m_Place);
    }

    return Place;
}

void ActorPlayable::MoveWeapon(float Seconds) noexcept
{
    static constexpr float kCurve = 0.25f;
    static constexpr float kHandOver = 0.95f;

    LerpOption Option = LerpOption::InTime(Seconds, kCurve);
    Option.m_HandOver = kHandOver;
    m_WeaponFrom = GetWeaponPlace();
    m_WeaponWay.Start(0.0f, 1.0f, Option);
}

uint8_t ActorPlayable::GetWeaponKind(void) const noexcept
{
    const WeaponSpec* const pSpec = m_pWeapons->FindSpec(m_pWeapons->GetCarried());

    return pSpec != nullptr ? static_cast<uint8_t>(pSpec->m_Kind) : 0;
}

float ActorPlayable::GetWeaponEffectSize(void) const noexcept
{
    static constexpr float kWithoutWeapon = 1.5f;

    const WeaponStrength* const pLevel = m_pWeapons->FindChosenStrength();

    return pLevel != nullptr ? pLevel->m_EffectSize : kWithoutWeapon;
}

uint8_t ActorPlayable::GetWeaponInHand(void) const noexcept { return m_bHasWeaponInHand ? static_cast<uint8_t>(GetWeaponKind() + 1) : 0; }

/** @brief How the weapon in the hand sounds. The first part of 0x1406C2AC0, with 0x1406AC370 (read). */
void ActorPlayable::SetWeaponSounds(void)
{
    const WeaponSpec* const pSpec = m_pWeapons->FindSpec(m_KnownWeapon);

    if (m_pCommon == nullptr || pSpec == nullptr)
    {
        return;
    }

    const auto Kind = static_cast<size_t>(pSpec->m_Kind);
    const size_t Speed = GetSwingLevel();
    const int32_t Level = std::clamp<int32_t>(WeaponMan::GetLevel(m_KnownWeapon), 0, static_cast<int32_t>(WeaponSpec::kLevels) - 1);
    const size_t Size = pSpec->m_Sizes[Level];

    if (Kind < std::size(m_pCommon->m_WeaponKinds))
    {
        SetSoundSwitch(m_pCommon->m_WeaponKindSwitch.Get(), m_pCommon->m_WeaponKinds[Kind].Get());
    }

    if (Speed < std::size(m_pCommon->m_WeaponSpeeds))
    {
        SetSoundSwitch(m_pCommon->m_WeaponSpeedSwitch.Get(), m_pCommon->m_WeaponSpeeds[Speed].Get());
    }

    if (Size < std::size(m_pCommon->m_WeaponSizes))
    {
        SetSoundSwitch(m_pCommon->m_WeaponSizeSwitch.Get(), m_pCommon->m_WeaponSizes[Size].Get());
    }
}

void ActorPlayable::OnWeaponChange(void)
{
    m_KnownWeapon = m_pWeapons->GetCarried();
    m_pNumbers->SetWeapon(m_pWeapons->FindSpec(m_pWeapons->GetCarried()));
    SetWeaponSounds();

    static constexpr const char* kSheathes[] = { "right_sheathe_sws", "right_sheathe_swl", "right_sheathe_spr" };
    static constexpr const char* kBone = "RightSheathe";

    const physics_bone_param_package* const pValues = app_physics_bone_manager::GetInstance().GetValues();
    tp::mot::CMotionManagerBase* const pManager = GetMotion().GetManager();
    const uint8_t Kind = GetWeaponKind();

    if (pValues == nullptr || pManager == nullptr || Kind >= std::size(kSheathes))
    {
        return;
    }

    if (const physics_bone_param_package::Sheathe* const pSheathe = pValues->FindSheathe(kSheathes[Kind]))
    {
        pManager->GetPhysicsBones().Replace(pSheathe->MakeBone(kBone), *pManager);
    }
}

bool ActorPlayable::ExecuteSecond(float Seconds)
{
    m_WeaponWay.Update(Seconds);

    return ActorActionBody::ExecuteSecond(Seconds);
}

void ActorPlayable::Recover(float Seconds)
{
    m_Magic.Update(Seconds);

    // In 0x1406C4430: both hands are needed, or it is no place for a weapon.
    if (!HasFreeHands() || m_ActionMode != ActionMode::Field)
    {
        SetWeaponInHand(false);
    }

    auto* const pNumbers = dynamic_cast<CPlayerParam*>(GetParameters());
    const StatusSpecLevel* const pLevel = pNumbers != nullptr ? pNumbers->GetLevelSpec() : nullptr;

    if (pLevel == nullptr)
    {
        return;
    }

    const auto* const pDamage = dynamic_cast<const StateActionDamage*>(GetState());
    m_Recovery.Update(Seconds, *pNumbers, *pLevel, IsAlive() && (pDamage == nullptr || !pDamage->IsDead()), m_Magic.IsMagicFree());

    if (pNumbers->LevelUp()) // 0x1406726C0
    {
        ShowLevelUp(std::nullopt);
    }

    if (m_bMagicStaysFull)
    {
        pNumbers->SetMagic(pNumbers->GetMaxMagic());
    }
}

void ActorPlayable::AdjustPose(float Seconds)
{
    TurnNeck(Seconds);
    m_Collar.Update(Seconds, GetMotion());
}

void ActorPlayable::TurnNeck(float Seconds)
{
    // 0x1406C0120 (read): a script that leads the player has to ask for the neck.
    if (m_HeadBone < 0 || (IsLedByScript() && !m_bTurnsNeckForScript))
    {
        return;
    }

    if (m_bProhibitsNeck)
    {
        m_Neck.Reset(false);
    }

    const MoveMode Mode = GetController().m_Mode;
    m_Neck.Update(Seconds, GetHeadPlace(), Mode == MoveMode::Walk || Mode == MoveMode::Run || IsDashing());

    if (m_Neck.IsTurned())
    {
        TurnHead(m_Neck.GetYaw(), m_Neck.GetPitch());
    }
}

void ActorPlayable::OnWall(const CollisionHit& Wall) { ScriptWallLights::GetInstance().Touch(Wall); }

void ActorPlayable::LightUpAfterItem(size_t Benefit)
{
    if (m_pCommon == nullptr || Benefit >= std::size(m_pCommon->m_ItemFlashes))
    {
        return;
    }

    const PlayerCommonSpec::ItemFlash& Flash = m_pCommon->m_ItemFlashes[Benefit];
    PlayRimFlash(Flash.m_AtOnce.Get(), ModelRimFlashes::kItem);

    if (const char* const pLasting = Flash.m_Lasting.Get(); pLasting != nullptr && *pLasting != '\0')
    {
        GetRimFlashes().Stop(ModelRimFlashes::kItemLasts, true);
        PlayRimFlash(pLasting, ModelRimFlashes::kItemLasts);
    }
}

void ActorPlayable::RefuseMagic(void)
{
    static constexpr float kBlendFrames = 8.0f;

    if (m_pCommon == nullptr || m_RefusedSeconds > 0.0f)
    {
        return;
    }

    m_RefusedSeconds = m_pCommon->m_NoMagicSeconds;
    PlaySe(m_pCommon->m_NoMagicSound.Get());

    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        pBook->PlayRimFlash(m_pCommon->m_NoMagicFlash.Get(), ModelRimFlashes::kNoMagic);
        pBook->PlayMotion(m_pCommon->m_NoMagicMotion.Get(), false, false, kBlendFrames, 0.0f);
    }
}

void ActorPlayable::FadeNearCamera(float /*Seconds*/)
{
    const CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Feet = GetPosition();
    const CVector Up = GetEyePlace(false).GetColumn(tp::K_MATH::kTranslationColumn) - Feet;
    const float Square = tp::K_MATH::DotProduct(Up, Up);
    const float Share = Square > 0.0f ? std::clamp(tp::K_MATH::DotProduct(Camera - Feet, Up) / Square, 0.0f, 1.0f) : 0.0f;

    AddDither(GetShareSeen(tp::K_MATH::GetLength(Camera - Feet - Up * Share), true));
}

void ActorPlayable::LastUpdate(float Seconds)
{
    ActorActionBody::LastUpdate(Seconds);
    m_Magic.LastUpdate();
    m_MagicMarker.Update(*this, Seconds);
    m_RefusedSeconds = std::max(0.0f, m_RefusedSeconds - Seconds);
    ScriptWallLights::GetInstance().Update();

    LookForLadder();
    m_AutoWalk.LastUpdate(GetPosition());

    if (m_HeadBone >= 0 && !m_bProhibitsNeck)
    {
        m_Neck.Choose(Seconds, *this, GetHeadPlace());
    }
}

bool ActorPlayable::IsOnLadder(void) const noexcept { return dynamic_cast<const StateActionLadder*>(GetState()) != nullptr; }

bool ActorPlayable::IsHeldByLadder(void) const noexcept
{
    const auto* const pLadder = dynamic_cast<const StateActionLadder*>(GetState());

    return pLadder != nullptr && pLadder->IsHolding();
}

void ActorPlayable::BeginSpecial(void)
{
    ActionStateController& Controller = GetController();
    const MoveMode Before = Controller.m_Mode;

    Controller = {};
    Controller.m_PreviousMode = Before;
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_bMayNotJump = true;

    StopAction();
    StopMoving();
    StopRise();
    RemoveAllPushes();
    ClearMagic();
    SetRateOfState(Rate::Stick, 0.0f);
    SetRateOfState(Rate::TurnSpeed, 0.0f);
    SetRateOfState(Rate::Gravity, 0.0f);
}

void ActorPlayable::EndSpecial(void) noexcept
{
    SetRootWayRate(0.0f, false);
    SetRootTurnRate(0.0f);
    SetRateOfState(Rate::Stick, 1.0f);
    SetRateOfState(Rate::TurnSpeed, 1.0f);
    SetRateOfState(Rate::Gravity, 1.0f);
}

bool ActorPlayable::CanBeginSpecial(void) const noexcept
{
    const MoveMode Mode = GetController().m_Mode;

    return IsAlive() && !IsInAir() && !IsLedByScript() && !IsForbidden(Forbidden_Special_maybe) && HasFreeHands() && IsJustMoving() &&
           (Mode <= MoveMode::Brake || Mode == MoveMode::Land);
}

bool ActorPlayable::HoldsBox(void) const noexcept { return dynamic_cast<const StateActionBoxMove*>(GetState()) != nullptr; }

void ActorPlayable::LookForLadder(void)
{
    // That a player who goes under cannot reach for one is ours: retail does not ask.
    if (!HasFreeHands() || IsForbidden(Forbidden_Ladder) || !IsAlive() || dynamic_cast<const StateActionDamage*>(GetState()) != nullptr ||
        dynamic_cast<const StateActionDrawn*>(GetState()) != nullptr)
    {
        return;
    }

    const CVector& Stick = GetStick();
    const CVector Direction = tp::K_MATH::GetLength(Stick) > 0.0f ? tp::K_MATH::GetDirection(Stick) : CVector();

    const bool IsSideView = CGameTask::GetInstance().IsSideView();
    const Ladders::Reach& FromSide = m_ActionMode == ActionMode::Room ? Ladders::kInSideRoom : Ladders::kFromSide;
    const Ladders::Reach& From = IsSideView ? FromSide : Ladders::kUsual;

    if (const Ladder* const pLadder = Ladders::GetInstance().Find(GetPosition(), Direction, GetAirTime() > 0.0f, From))
    {
        RequestState(std::make_unique<StateActionLadder>(*this, *pLadder));
    }
}

void ActorPlayable::OnActionStart(const char* Name) noexcept
{
    ActorActionBody::OnActionStart(Name);
    m_TargetTurn.Stop();
    m_Neck.SetLooksAtBook(false);
    m_WeaponBones.reset();

    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        pBook->Lead(nullptr, {});
        pBook->SetSideOfAction(std::nullopt);
        pBook->EndLimit();
    }
}

bool ActorPlayable::AreHandsFree(void) const noexcept
{
    static constexpr uint32_t kPaused = 0x1;

    return !IsLedByScript() && (CScriptMan::GetInstance().GetPause() & kPaused) == 0;
}

void ActorPlayable::ResetStatus(void) noexcept
{
    m_Reserved = StatusReserve::None;
    m_WaitingAction.reset();
    m_ScriptAction = {};
    m_AutoWalk.Stop();
    m_NoJumpSeconds = 0.0f;
    m_PassingSeconds = 0.0f;
    SetInWay(true);

    // Down to the ground if it is not there.
    if (IsInAir())
    {
        CMatrix Place = GetMatrix();
        Place.SetColumn(tp::K_MATH::kTranslationColumn, m_FloorPoint);
        PlaceAt(Place, true);
    }

    StandStill();
    m_Magic.Clear();
    GetController() = {};
    RequestState(std::make_unique<StateActionMove>(*this));
    ChangeState();
    m_ForbiddenNow = kEverything;
}

/** @brief Not built: its shots go (0x14053C9D0), and the pad does not shake any more. */
void ActorPlayable::EnterScene(bool ActsAlong)
{
    ResetStatus();
    m_Hands = {};
    RequestState(std::make_unique<StateActionCutScene>(*this));
    ChangeState();
    SetMovedByScene(!ActsAlong);
    CameraManager::GetInstance().GetShakes().StopAll();
}

void ActorPlayable::LeaveScene(void)
{
    SetMovedByScene(false);
    ResetStatus();
}

/** @brief Not built: hair and cloth go on as they hang (0x140152560), here they come to rest; and the tired way to stand. */
void ActorPlayable::StandLike(const CMatrix& Place, const std::string& Motion, float Frame)
{
    static constexpr const char* kWithWeapon[] = { "_sws_idle_lp", "_swl_idle_lp", "_spr_idle_lp" };
    static constexpr const char* kIdle = "_idle_lp";
    static constexpr float kDepth = 500.0f; // as in PlaceAt
    static constexpr float kAbove = 0.05f;

    const auto IsPlaying = [&Motion](const char* pName) { return Motion.find(pName) != std::string::npos; };

    SetWeaponInHand(std::ranges::any_of(kWithWeapon, IsPlaying));
    PlaceAt(Place, false);
    PutOnFloor(kDepth, false, kAbove);
    ResetStatus();
    SetNextStart(IsPlaying(kIdle) ? Frame : 0.0f);
    GetPhysics().RequestReset(true);
}

void ActorPlayable::UpdateReserved(void)
{
    static constexpr int32_t kMessage = 215; // to the map's script

    if (!IsStatusReserved())
    {
        return;
    }

    const bool Stands = dynamic_cast<const StateActionMove*>(GetState()) != nullptr && GetController().m_Mode == MoveMode::Stand;
    m_ForbiddenNow = kEverything;

    if (IsInAir() || (!Stands && !IsLedByScript()))
    {
        return;
    }

    ScriptAction GoesOn = std::move(m_ScriptAction);
    ResetStatus();

    if (GoesOn.m_Kind != ScriptAction::Kind::None)
    {
        DoForScript(std::move(GoesOn));
    }

    ScriptCallbacks::GetInstance().AnnounceMessage(kMessage);
}

/** @brief With the first part of 0x1406C66D0 (read): while its reset is reserved it does not go where its own way leads. */
bool ActorPlayable::ExecuteThird(float Seconds)
{
    const bool GoesOn = ActorActionBody::ExecuteThird(Seconds);

    if (m_Reserved == StatusReserve::NoWay || (m_Reserved == StatusReserve::NoWayInAir && IsInAir()))
    {
        SetWay({ 0.0f, m_Way.m_Y, 0.0f });
    }

    GoAlongPicture();

    return GoesOn;
}

void ActorPlayable::StartAutoWalk(float Yaw, AutoWalk::Pace How, std::function<void(void)> OnDone)
{
    const CVector& Stick = GetStick();
    const bool IsStickOut = tp::K_MATH::DotProduct(Stick, Stick) > 0.0f;

    ClearMagic();
    m_AutoWalk.Start(Yaw, IsStickOut ? CCamera::GetYawOf(Stick) : Yaw, How, std::move(OnDone));
}

void ActorPlayable::StartAutoWalkTo(const CVector& Goal, AutoWalk::Pace How, std::function<void(void)> OnDone)
{
    const CVector& Stick = GetStick();
    const bool IsStickOut = tp::K_MATH::DotProduct(Stick, Stick) > 0.0f;

    ClearMagic();
    m_AutoWalk.StartTo(Goal, GetPosition(), IsStickOut ? CCamera::GetYawOf(Stick) : GetYaw(), How, std::move(OnDone));
}

bool ActorPlayable::IsJumpingInSideRoom(void) const noexcept
{
    return m_ActionMode == ActionMode::Room && CGameTask::GetInstance().IsSideView() && IsInAir();
}

CVector ActorPlayable::TurnStick(void) const noexcept
{
    StickInput Stick = m_Hands.m_Move;

    if (CGameTask::GetInstance().IsSideView() && m_ActionMode != ActionMode::Room && !m_bGoesAlongPicture)
    {
        Stick.m_Y = 0.0f;
    }

    return TurnByCamera(CameraManager::GetInstance().GetMatrix(), Stick);
}

void ActorPlayable::GoAlongPicture(void) noexcept
{
    if (!CGameTask::GetInstance().IsSideView() || (m_ActionMode != ActionMode::Room && !m_bGoesAlongPicture) || !HasFreeHands() ||
        IsLedByScript() || CScriptMan::GetInstance().GetPause() != 0)
    {
        return;
    }

    const CVector Left = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    const CVector Along = tp::K_MATH::GetDirection({ Left.m_X, 0.0f, Left.m_Z });
    const CVector Way = Along * tp::K_MATH::DotProduct(m_Way, Along);

    SetWay({ Way.m_X, m_Way.m_Y, Way.m_Z });
}

void ActorPlayable::PrepareExecute(float Seconds)
{
    static constexpr uint32_t kNotInRooms = Forbidden_Attack | Forbidden_Magic | Forbidden_Guard | Forbidden_Dodge; // 0x1406C7920

    if (m_KnownWeapon != m_pWeapons->GetCarried())
    {
        OnWeaponChange(); // whoever has chosen it: a menu, a script or a quick list
    }

    m_NoJumpSeconds = std::max(m_NoJumpSeconds - Seconds, 0.0f);
    m_PassingSeconds = std::max(m_PassingSeconds - Seconds, 0.0f);
    m_ForbiddenNow = m_ForbiddenByScript | (m_NoJumpSeconds > 0.0f ? Forbidden_Jump | Forbidden_SecondJump : 0u) |
                     (m_ActionMode == ActionMode::Room ? kNotInRooms : 0u);
    UpdateReserved();
    m_Hands = AreHandsFree() && !IsStatusReserved() ? m_Input : PlayerInput();

    if (m_AutoWalk.IsOn())
    {
        m_Hands = {};
        Forbid(m_AutoWalk.GetForbidden());
        SetRawStick({});
        SetStick(m_AutoWalk.Update(GetPosition(), Seconds));
    }
    else
    {
        SetRawStick(m_Hands.m_Move);
        SetStick(GetForcedStick(TurnStick()));
    }

    UpdateLockOn();
    ActorActionBody::PrepareExecute(Seconds);
    m_TargetTurn.Update(*this, m_Targets, Seconds);
}

void ActorPlayable::UpdateModel(float Seconds)
{
    if (m_bIsForcedToStay)
    {
        DropWay();
    }

    GetFace().Update(GetLook());
    ActorActionBody::UpdateModel(Seconds);
    UpdateTargets(Seconds);
}

/** @brief The functions of 0x1406D06F0 (read), one after the other. */
ActorFace::Look ActorPlayable::GetLook(void) const noexcept
{
    if (const auto* const pDamage = dynamic_cast<const StateActionDamage*>(GetState()))
    {
        return pDamage->IsDead() ? ActorFace::Look::Dead : ActorFace::Look::Hurt;
    }

    if (GetCurrentWish() >= Wish::Light)
    {
        return ActorFace::Look::Fights;
    }

    const bool IsAlert = m_bHasWeaponInHand || BattleStatus::GetInstance().GetState() != BattleStatus::State::None || !m_Magic.IsEmpty();

    return IsAlert ? ActorFace::Look::Alert : ActorFace::Look::Usual;
}

/** @brief In 0x1406C2D10 (read): nobody is aimed at in the scenes of scripts, and for a moment after them. */
void ActorPlayable::UpdateTargets(float Seconds)
{
    static constexpr float kPause = 0.5f;

    m_NoTargetSeconds = AreHandsFree() ? std::max(m_NoTargetSeconds - Seconds, 0.0f) : kPause;

    if (m_NoTargetSeconds > 0.0f)
    {
        m_Targets.Clear();

        return;
    }

    const bool IsOwnCamera = !m_bIsBuddy && CameraManager::GetInstance().IsActive(CSnowCamera::GetInstance());
    m_Targets.Update({ this, GetStick(), m_bIsBuddy ? GetMatrix() : CSnowCamera::GetInstance().GetMatrix(), IsOwnCamera }, Seconds);
}

void ActorPlayable::SetForbiddenByScript(uint32_t Actions, bool IsForbidden) noexcept
{
    m_ForbiddenByScript = IsForbidden ? m_ForbiddenByScript | Actions : m_ForbiddenByScript & ~Actions;
}

bool ActorPlayable::CanJumpAgain(void) const noexcept
{
    return !IsForbidden(Forbidden_Jump | Forbidden_SecondJump) && m_ActionMode != ActionMode::Room && ActorActionBody::CanJumpAgain();
}

const MoveStage& ActorPlayable::GetWalkStage(void) const noexcept
{
    return m_ActionMode == ActionMode::Other ? GetRunnerSpec().m_WalkHolding_maybe : ActorActionBody::GetWalkStage();
}

const RunStage& ActorPlayable::GetRunStage(void) const noexcept
{
    return m_ActionMode == ActionMode::Other ? GetRunnerSpec().m_RunHolding_maybe : ActorActionBody::GetRunStage();
}

const AirStage& ActorPlayable::GetJumpStage(void) const noexcept
{
    return m_ActionMode == ActionMode::Room    ? GetRunnerSpec().m_RoomJump
           : m_ActionMode == ActionMode::Other ? GetRunnerSpec().m_OtherJump
                                               : ActorActionBody::GetJumpStage();
}

std::optional<int32_t> ActorPlayable::GetScriptSpeedMode(void) const noexcept
{
    return IsLedByScript() ? std::optional(m_ScriptAction.m_SpeedMode) : std::nullopt;
}

void ActorPlayable::DoForScript(ScriptAction Action)
{
    static constexpr float kNoJumpSeconds = 0.3f; // the button that ends a talk must not make the player jump

    if (dynamic_cast<const StateActionDrawn*>(GetState()) != nullptr)
    {
        return;
    }

    m_NoJumpSeconds = Action.m_Kind == ScriptAction::Kind::None && IsLedByScript() ? kNoJumpSeconds : m_NoJumpSeconds;
    Action.m_SpeedMode = m_NextSpeedMode != 0 ? m_NextSpeedMode : Action.m_SpeedMode;
    Action.m_Arrival = m_NextArrival != ScriptAction::Arrival::OnTheSpot ? m_NextArrival : Action.m_Arrival;
    Action.m_Ignored = m_NextIgnored >= 0.0f ? m_NextIgnored : Action.m_Ignored;
    m_NextSpeedMode = 0;
    m_NextArrival = ScriptAction::Arrival::OnTheSpot;
    m_NextIgnored = -1.0f;

    if (m_ScriptAction.m_Kind == ScriptAction::Kind::Look && Action.m_Kind != ScriptAction::Kind::Look &&
        Action.m_Kind != ScriptAction::Kind::None)
    {
        m_WaitingAction = std::move(Action);
        return;
    }

    m_ScriptAction = std::move(Action);

    if (!IsLedByScript() || IsStatusReserved())
    {
        return;
    }

    if (auto* const pEvent = dynamic_cast<StateActionEvent*>(GetState()))
    {
        pEvent->Begin();
        return;
    }

    RequestState(std::make_unique<StateActionEvent>(*this));
    ChangeState();
}

void ActorPlayable::EndScriptMode(void) noexcept
{
    // 0x1406E8BC0 (read): a talk that has begun meanwhile goes on.
    ScriptAction Nothing;
    Nothing.m_Talk = m_ScriptAction.m_Talk;
    Nothing.m_TalkPartner = m_ScriptAction.m_TalkPartner;

    DoForScript(std::move(Nothing));
    m_WaitingAction.reset();
}

/** @brief 0x1406B75E0 (read). */
bool ActorPlayable::TakeNextScriptAction(void)
{
    if (!m_WaitingAction.has_value())
    {
        return false;
    }

    m_ScriptAction = std::move(*m_WaitingAction);
    m_WaitingAction.reset();

    return true;
}

/** @brief Tells the script, once. What it asks for then may already be the next action. */
void ActorPlayable::FinishScriptAction(void)
{
    if (const std::function<void(void)> OnDone = std::exchange(m_ScriptAction.m_OnDone, nullptr))
    {
        OnDone();
    }
}

float ActorPlayable::GetDeadlyFall(void) const noexcept
{
    static constexpr float kDeadlyFall = 80.0f;

    return kDeadlyFall;
}

void ActorPlayable::OnDeadlyFall(void) { capgras::NotBuilt(0x1406CB040, "a player who has fallen too deep: StateActionDamage 9"); }

void ActorPlayable::TellScripts(int32_t Message) const
{
    if (!m_bIsBuddy)
    {
        ActorActionBody::TellScripts(Message);
    }
}

void ActorPlayable::OnDeadlyGround(const CollisionHit& Ground)
{
    if (m_bIsBuddy)
    {
        return; // PartnerSwitch brings it back
    }

    if (dynamic_cast<const StateActionDrawn*>(GetState()) == nullptr && CScriptMan::GetInstance().GetPause() == 0)
    {
        RequestState(std::make_unique<StateActionDrawn>(*this, Ground));
    }
}

std::string ActorPlayable::GetDash(void) const { return IsFastDash() ? "dash2_" : "dash_"; }

const char* ActorPlayable::GetModeName(void) const noexcept
{
    return m_ActionMode == ActionMode::Room ? "rm" : m_ActionMode == ActionMode::Other ? "ms" : "";
}

std::string ActorPlayable::GetStandAction(void) const { return std::string(GetModeName()) + "stay"; }

std::string ActorPlayable::GetWalkAction(int32_t Side, bool Begins) const
{
    return std::string(GetModeName()) + "walk_" + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetRunAction(int32_t Side, bool Begins) const
{
    return std::string(GetModeName()) + "run_" + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetDashAction(int32_t Side, bool Begins) const { return GetDash() + kSides[Side] + (Begins ? "_begin" : ""); }

std::string ActorPlayable::GetBrakeAction(int32_t Side) const
{
    const ActionStateController& Controller = GetController();
    const std::string Named = kSides[Side];

    if (Controller.m_bLandsGoingOn && Controller.m_JumpedFrom == MoveKind::Dash)
    {
        return GetDash() + "land_accel_end";
    }

    if (Controller.m_bLandsGoingOn)
    {
        const std::string Land = Controller.m_JumpedFrom == MoveKind::Walk ? "walk_land_accel" : "move_land_accel";

        return GetModeName() + Land + (Side != ActionStateController::kFront ? "_" + Named : "") + "_end";
    }

    if (Controller.m_bDashes)
    {
        return GetDash() + Named + "_end";
    }

    // Whoever walks but still has the speed of running stops like a runner.
    const bool Ran = Controller.m_Mode == MoveMode::Run ||
                     (Controller.m_Mode == MoveMode::Walk && GetWalkStage().m_Speed < tp::K_MATH::GetLength(GetSpeedVector()));

    return GetModeName() + (Ran ? "run_" + Named + (Controller.m_bIsBeginning ? "_end_odd" : "_end") : "walk_" + Named + "_end");
}

std::string ActorPlayable::GetStart(MoveKind From, bool ByMode) const
{
    if (From == MoveKind::Dash)
    {
        return GetDash();
    }

    return std::string(ByMode ? GetModeName() : "") + (From == MoveKind::None ? "stay_" : "move_");
}

std::string ActorPlayable::GetJumpAction(MoveKind From, bool Begins) const
{
    return GetStart(From, true) + "jump" + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetSecondJumpAction(MoveKind From) const { return GetStart(From, false) + "double_jump"; }

std::string ActorPlayable::GetFallAction(MoveKind From) const
{
    return GetStart(From, true) + (GetController().m_bFallsDeep ? "highfall" : "fall");
}

std::string ActorPlayable::GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const
{
    const bool IsDeep = GetController().m_bFallsDeep;
    const std::string Start = From == MoveKind::Walk && GoesOn && !IsDeep ? std::string(GetModeName()) + "walk_" : GetStart(From, true);
    const std::string End = Side != ActionStateController::kFront ? std::string("_") + kSides[Side] : std::string();

    return Start + (IsDeep ? "highland" : GoesOn ? "land_accel" : "land") + End;
}

} // namespace snow
