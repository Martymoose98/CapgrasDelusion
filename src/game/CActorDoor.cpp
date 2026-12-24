#include "game/CActorDoor.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <numbers>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CSnowCamera.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"

using tp::K_MATH::CVector;

static constexpr int kForwardColumn = 2;

bool CActorDoor::s_bIsCameraReserved = false;

/** @brief The motions of a door, in the order of the list that the program has for the class (its models' +0x48 in 0x141101BC0). */
static constexpr const char* kMotions[] = {
    "_CLOSE^LO_01",    "_OPEN^LO_01",    "_CLOSE_01",    "_OPEN_01",    // one that opens by itself
    "_01_CLOSE^LO_01", "_01_OPEN^LO_01", "_01_CLOSE_01", "_01_OPEN_01", // by hand, from behind
    "_01_CLOSE^LO_02", "_01_OPEN^LO_02", "_01_CLOSE_02", "_01_OPEN_02", // from the front
    "_02_CLOSE^LO_01", "_02_OPEN^LO_01", "_02_CLOSE_01", "_02_OPEN_01", // the same by the hand of the boy, whose arms are shorter
    "_02_CLOSE^LO_02", "_02_OPEN^LO_02", "_02_CLOSE_02", "_02_OPEN_02",
};

/** @brief The places in that list. */
enum HandMotion : int32_t
{
    HandMotion_Closed = 4,
    HandMotion_Opened = 5,
    HandMotion_Closing = 6,
    HandMotion_Opening = 7,

    HandMotion_Side = 4,
    HandMotion_Boy = 8,
};

enum NearMotion : int32_t
{
    NearMotion_Closed = 0,
    NearMotion_Opened = 1,
    NearMotion_Closing = 2,
    NearMotion_Opening = 3,
};

/** @brief 0x1403B0C50 (read). */
static bool IsBoyPlayed(void) noexcept
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    return pPlayer != nullptr && pPlayer->GetPlayerNumber() == snow::PlayerSeed::kBoy;
}

static int32_t GetHandMotion(HandMotion Motion) noexcept
{
    return Motion + (IsBoyPlayed() ? HandMotion_Boy : 0);
}

void CActorDoor::Prepare(std::string_view ModelName)
{
    // The table at 0x1411010D0 has three rows for the doors in general, by the last letter of the model's name, and six for single ones,
    // which are not here: they reach a little farther or nearer.
    static constexpr float kHandReach = 0.9f;
    static constexpr float kHandShowDistance = 7.2f;
    static constexpr float kNearReach = 7.0f;
    static constexpr float kNearCloseDistance = 20.0f;
    static constexpr float kLeastPlayerFacing = 0.3f;
    static constexpr float kAnyFacing = -1.0f;

    const int Kind = ModelName.empty() ? '\0' : tolower(static_cast<unsigned char>(ModelName.back()));
    const bool IsByHand = Kind == 'a' || Kind == 'b'; // with one leaf, or with two

    m_Way = IsByHand ? Way::Hand : Way::Near;
    m_bHasTwoLeaves = Kind == 'b';
    m_Reach = IsByHand ? kHandReach : kNearReach;
    m_ShowDistance = IsByHand ? kHandShowDistance : 0.0f;
    m_CloseDistance = IsByHand ? 0.0f : kNearCloseDistance;
    m_LeastPlayerFacing = kLeastPlayerFacing;
    m_LeastFacing = kAnyFacing;

    PlayNumber(IsByHand ? GetHandMotion(HandMotion_Closed) : NearMotion_Closed, true, 0.0f);
    OfferUse();

    const CVector Position = GetPosition();
    capgras::Log("door %d, %.*s, is at (%.2f %.2f %.2f), with %d motions", m_Number, static_cast<int>(ModelName.size()), ModelName.data(),
                 Position.m_X, Position.m_Y, Position.m_Z, GetMotion().IsCreated() ? GetMotion().GetMotions().GetCount() : 0);
}

void CActorDoor::PlayNumber(int32_t Motion, bool Loops, float BlendSeconds, float StartFrame)
{
    const int32_t Named = GetMotion().IsCreated() ? GetMotion().Find(kMotions[Motion]) : tp::mot::MotionPackages::kNoMotion;

    if (Named == tp::mot::MotionPackages::kNoMotion)
    {
        return;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Named;
    Order.m_bLoops = Loops;
    Order.m_BlendTime = BlendSeconds;
    Order.m_Frame = StartFrame;
    Play(0, Order);
}

bool CActorDoor::HasMotionEnded(void) noexcept
{
    const tp::mot::MotionChannel* const pChannel = GetMotion().IsCreated() ? GetMotion().GetChannel(0) : nullptr;

    return pChannel == nullptr || pChannel->HasEnded();
}

int32_t CActorDoor::GetSideOf(const CActor& Other) const noexcept
{
    const CVector Forward = GetMatrix().GetColumn(kForwardColumn);
    const CVector Way = Other.GetPosition() - GetPosition();

    return Forward.m_X * Way.m_X + Forward.m_Y * Way.m_Y + Forward.m_Z * Way.m_Z > 0.0f ? 1 : 0;
}

tp::K_MATH::CMatrix CActorDoor::GetStandPlace(int32_t Side) const noexcept
{
    // From the door, by who it is, how many leaves it has and the side: 0x142B62B20, filled by 0x1400059E0.
    static constexpr CVector kPlaces[] = {
        { 0.5f, 0.0f, -0.891957f }, { 0.5f, 0.0f, 0.891957f }, { 0.0f, 0.0f, -0.917869f }, { 0.0f, 0.0f, 0.917869f },
        { 0.5f, 0.0f, -1.0f },      { 0.5f, 0.0f, 1.0f },      { 0.0f, 0.0f, -1.0f },      { 0.0f, 0.0f, 1.0f },
    };

    const CVector& Offset = kPlaces[(IsBoyPlayed() ? 4 : 0) + (m_bHasTwoLeaves ? 2 : 0) + Side];
    tp::K_MATH::CMatrix Place = GetMatrix() * tp::K_MATH::MakeRotationY(Side != 0 ? std::numbers::pi_v<float> : 0.0f);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(GetMatrix(), Offset));

    return Place;
}

bool CActorDoor::OpenByHand(snow::ActorPlayable& Player)
{
    m_Side = GetSideOf(Player);

    if (Player.HandleMessage({ ActorMessage::kOpensDoor, this, m_bHasTwoLeaves ? 1 : 0 }) == 0)
    {
        return false;
    }

    ActionTargets::GetInstance().RemoveOf(GetHandle());
    m_FramesToTell = kNothingToTell;

    return true;
}

void CActorDoor::StartOpening(bool ByHand)
{
    static constexpr float kBlendSeconds = 0.1f; // 0x140D4F044
    static constexpr float kPushedFrame = 10.0f; // of two leaves that are pushed: in 0x140585BD0

    m_bIsOpen = true;
    m_bIsOpenByHand = ByHand;
    m_bIsJustOpened = ByHand;

    const bool IsPushed = ByHand && m_bHasTwoLeaves && m_Side == 1;
    PlayNumber(m_Way == Way::Near ? NearMotion_Opening : GetHandMotion(HandMotion_Opening) + m_Side * HandMotion_Side, false,
               kBlendSeconds, IsPushed ? kPushedFrame : 0.0f);
}

void CActorDoor::Open(bool AtOnce)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (m_bIsOpen || pPlayer == nullptr)
    {
        return;
    }

    m_Side = GetSideOf(*pPlayer);

    if (AtOnce)
    {
        m_bIsOpen = true;
        m_bIsOpenByHand = false;
        PlayNumber(m_Way == Way::Near ? NearMotion_Opened : GetHandMotion(HandMotion_Opened), true, 0.0f);

        return;
    }

    StartOpening(false);
    ActionTargets::GetInstance().RemoveOf(GetHandle());
    m_FramesToTell = kNothingToTell;
}

/** @brief 0x14010B7C0 (read). */
void CActorDoor::Close(bool AtOnce)
{
    static constexpr float kBlendSeconds = 0.1f;

    if (!m_bIsOpen)
    {
        return;
    }

    m_bIsOpen = false;

    if (m_Way != Way::Near)
    {
        m_FramesToTell = 1;
    }

    if (AtOnce)
    {
        PlayNumber(m_Way == Way::Near ? NearMotion_Closed : GetHandMotion(HandMotion_Closed), true, 0.0f);
        return;
    }

    PlayNumber(m_Way == Way::Near ? NearMotion_Closing : GetHandMotion(HandMotion_Closing) + m_Side * HandMotion_Side, false,
               kBlendSeconds);
}

/** @brief The player can use it again. 0x14010BAA0 (read). */
void CActorDoor::OfferUse(void)
{
    static constexpr float kReachUp = 2.0f; // 0x140D4F098

    ActionTargets::GetInstance().RemoveOf(GetHandle());

    if (m_Way == Way::Near || m_bIsLocked || m_bIsKeptShut)
    {
        return;
    }

    static constexpr int32_t kOpens = 1; // the symbol of its marker

    ActionTarget New;
    New.m_Symbol = kOpens;
    New.m_Id = ActionTarget::kNoId;
    New.m_Actor = GetHandle();
    New.m_Place = GetMatrix();
    New.m_ShowDistance = m_ShowDistance;
    New.m_Reach = m_Reach;
    New.m_ReachUp = kReachUp;
    New.m_LeastPlayerFacing = m_LeastPlayerFacing;
    New.m_LeastFacing = m_LeastFacing;
    New.m_bStaysAfterUse = true;
    ActionTargets::GetInstance().Add(New);
}

/** @brief The script gets the door's number and the side on which the player is. */
void CActorDoor::TellScript(const char* pFunction) const
{
    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer(); pPlayer != nullptr && m_Number >= 0)
    {
        ScriptValues Arguments;
        Arguments.Add(m_Number);
        Arguments.Add(GetSideOf(*pPlayer));
        ScriptCallbacks::GetInstance().Request(pFunction, &Arguments);
    }
}

int32_t CActorDoor::HandleMessage(const ActorMessage& Message)
{
    const bool IsOn = Message.m_Value != 0;

    switch (Message.m_Number)
    {
    case ActorMessage::kUsed:
        if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
        {
            const bool WaitsForHand = !m_bIsLocked && !m_bIsKeptShut && m_Way != Way::Near && !m_bIsOpen;

            // The script hears of a locked door, too, but not of one that stays shut because the player has no hand free.
            if (!WaitsForHand || OpenByHand(*pPlayer))
            {
                TellScript("PlayerActionDoor");
            }
        }

        break;

    case Message_Guard:
        m_GuardArea = Message.m_Value;
        m_GuardGroup = Message.m_Count;
        break;

    case Message_Lock:
        if (m_bIsLocked != IsOn)
        {
            m_bIsLocked = IsOn;
            m_FramesToTell = kNothingToTell;
            OfferUse();
        }

        break;

    case Message_ClosesItself:
        m_bClosesItself = IsOn;
        break;

    case Message_Show:
        SetShown(IsOn);
        break;

    case Message_Open:
        Open(IsOn);
        break;

    case Message_Close:
        Close(IsOn);
        break;

    default:
        break;
    }

    return 0;
}

bool CActorDoor::IsKeptShut(void) const noexcept
{
    const ScriptActors& Actors = ScriptActors::GetInstance();

    if (m_GuardArea < 0)
    {
        return false;
    }

    for (size_t Index = 0; const CActor* const pActor = Actors.Find(m_GuardGroup, Index); ++Index)
    {
        if (pActor->IsAlive() && !pActor->IsDead() && ScriptCallbacks::GetInstance().IsInside(m_GuardArea, pActor->GetPosition()))
        {
            return true;
        }
    }

    return false;
}

void CActorDoor::EndCamera(void) noexcept
{
    m_CameraStep = CameraStep::None;
    CSnowCamera::GetInstance().EndDoorDistance();
}

void CActorDoor::UpdateCamera(const snow::ActorPlayable& Player, float Seconds)
{
    /** @brief From which frame of the player's motion on, and how near; the boy is smaller, and the walls are in the way of two leaves. */
    struct Shot
    {
        const char* m_pMotion;
        float m_Frame;
        bool m_bIsWithoutWalls;
        float m_DistanceOfBoy;
        float m_Distance;
        float m_Rate;
    };

    static constexpr Shot kShots[] = {
        { "NIER013_doorPull", 60.0f, false, 1.1f, 0.9f, 0.04f },
        { "NIER013_doorPush", 50.0f, false, 1.1f, 0.9f, 0.04f },
        { "NIER013_doorPull_l", 20.0f, true, 0.68f, 0.65f, 0.08f },
        { "NIER013_doorPull_r", 20.0f, true, 0.68f, 0.65f, 0.08f },
    };

    static constexpr float kWaitSeconds = 0.5f; // 0x140D4F070
    static constexpr float kFarthest = 4.0f;    // metres from the door, on the ground

    CSnowCamera& Camera = CSnowCamera::GetInstance();

    if (m_bHasNoWalls && !m_bIsOpen && m_CameraStep == CameraStep::None)
    {
        m_bHasNoWalls = false;
        SetCollisionEnabled(true);
    }

    if (s_bIsCameraReserved && m_bIsJustOpened)
    {
        if (Camera.IsWithinLimits())
        {
            m_CameraStep = CameraStep::Waits;
            m_CameraSeconds = 0.0f;
        }

        s_bIsCameraReserved = false;
        m_bIsJustOpened = false;
    }

    m_CameraSeconds += Seconds;

    switch (m_CameraStep)
    {
    case CameraStep::None:
        break;

    case CameraStep::Waits:
    {
        if (m_CameraSeconds < kWaitSeconds)
        {
            break;
        }

        const tp::mot::MotionChannel* const pChannel = Player.GetMotion().GetChannel(0);
        const tp::mot::MotionPlayer* const pPlaying = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;
        const auto IsPlaying = [&Player, pPlaying](const Shot& One)
        { return pPlaying != nullptr && pPlaying->GetMotion() == Player.GetMotion().Find(One.m_pMotion); };
        const Shot* const pShot = std::ranges::find_if(kShots, IsPlaying);

        if (pShot == std::end(kShots))
        {
            m_CameraStep = CameraStep::None;
        }
        else if (pPlaying->GetFrame() >= pShot->m_Frame)
        {
            Camera.StartDoorDistance(IsBoyPlayed() ? pShot->m_DistanceOfBoy : pShot->m_Distance, pShot->m_Rate);
            m_CameraAhead = Player.GetMatrix().GetColumn(kForwardColumn);
            m_CameraStep = CameraStep::Turns;

            if (pShot->m_bIsWithoutWalls)
            {
                SetCollisionEnabled(false);
                m_bHasNoWalls = true;
            }
        }

        break;
    }

    case CameraStep::Turns: // retail waits for two of the camera's flags here, which were not followed (+0x9660 and +0x97B8)
        m_CameraStep = CameraStep::IsNear;
        break;

    case CameraStep::IsNear:
    {
        const CVector Way = Player.GetPosition() - GetPosition();
        const CVector View = CameraManager::GetInstance().GetMatrix().GetColumn(kForwardColumn);
        const bool LooksBack = View.m_X * m_CameraAhead.m_X + View.m_Z * m_CameraAhead.m_Z < 0.0f;

        if (LooksBack || std::hypot(Way.m_X, Way.m_Z) > kFarthest)
        {
            EndCamera();
        }

        break;
    }
    }
}

bool CActorDoor::ExecuteThird(float Seconds)
{
    static constexpr float kInside = 0.5f; // 0x140D4F070

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        return true;
    }

    if (const bool IsShut = IsKeptShut(); IsShut != m_bIsKeptShut)
    {
        m_bIsKeptShut = IsShut;
        m_FramesToTell = kNothingToTell;
        OfferUse();
    }

    UpdateCamera(*pPlayer, Seconds);

    if (m_bIsLocked || m_bIsKeptShut)
    {
        return true;
    }

    // It has closed: the script hears of it, and in the frame after that it can be used again.
    if (m_FramesToTell >= 0 && HasMotionEnded())
    {
        if (--m_FramesToTell == 0)
        {
            TellScript("PlayerCloseDoor");
        }

        if (m_FramesToTell < 0)
        {
            OfferUse();
        }
    }

    const CVector Way = pPlayer->GetPosition() - GetPosition();
    const float Distance = sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z);

    if (m_Way == Way::Near && !m_bIsOpen && Distance <= m_Reach - kInside)
    {
        Open(false);
    }

    // It shuts as soon as it was open, for the player's motion has led through it. Ours: one that a script has opened waits until nobody
    // stands in it.
    static constexpr float kPassage = 2.0f;
    const bool IsFree = m_bIsOpenByHand || Distance > kPassage;
    const bool ShouldClose = m_Way == Way::Hand ? HasMotionEnded() && IsFree : Distance >= m_CloseDistance;

    if (m_bIsOpen && m_bClosesItself && ShouldClose)
    {
        Close(false);
    }

    return true;
}

void CActorDoor::OnRemove(void)
{
    if (m_CameraStep != CameraStep::None)
    {
        EndCamera();
    }

    ActionTargets::GetInstance().RemoveOf(GetHandle());
    CActorModelBase::OnRemove();
}
