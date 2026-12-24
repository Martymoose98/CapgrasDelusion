#include "game/CActorBox.h"

#include <cmath>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptScenes.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr int32_t kChannels = 1;
static constexpr float kStep = 1.0f; // 0x14110DA40, metres

CActorBox::CActorBox(void) : CActorModelBase(kChannels)
{
    SetKind(Kind_Default);
}

void CActorBox::Prepare(std::string_view ModelName)
{
    static constexpr float kLargeHalf = 1.0f;
    static constexpr float kSmallHalf = 0.5f;
    static constexpr float kFacingLarge = 0.95f;
    static constexpr float kFacingSmall = 0.85f;
    static constexpr float kMarkerOver = 0.4f;     // 0x140161F10
    static constexpr float kMarkerOverTall = 3.5f; // 0x140AF75A0

    const auto Has = [ModelName](std::string_view Part) { return ModelName.find(Part) != std::string_view::npos; };
    const bool IsLarge = Has("020");
    m_HalfEdge = IsLarge ? kLargeHalf : kSmallHalf;
    m_LeastFacing = IsLarge ? kFacingLarge : kFacingSmall;
    m_MarkerHeight = Has("11") ? kMarkerOverTall : 2.0f * m_HalfEdge + kMarkerOver;
    m_bIsWooden = Has("seasidetown") || Has("bookshelf");
    m_Radius = 0.0f;
    m_HitRadius = m_HalfEdge;
    m_WaistOffset = { 0.0f, m_HalfEdge, 0.0f };
    SetUsable(true);
}

void CActorBox::SetUsable(bool IsUsable)
{
    static constexpr int32_t kSymbol = 5;
    static constexpr float kShowDistance = 3.0f;
    static constexpr float kReach = 1.5f;
    static constexpr float kReachUp = 0.05f;
    static constexpr float kPlayerFacing = 0.7f;

    ActionTargets::GetInstance().RemoveOf(GetHandle());

    if (!IsUsable || m_bIsLocked)
    {
        return;
    }

    ActionTarget Target;
    Target.m_Id = ActionTarget::kNoId;
    Target.m_Actor = GetHandle();
    Target.m_Place = GetMatrix();
    Target.m_ShowDistance = kShowDistance;
    Target.m_Reach = kReach;
    Target.m_ReachUp = kReachUp;
    Target.m_LeastFacing = m_LeastFacing;
    Target.m_LeastPlayerFacing = kPlayerFacing;
    Target.m_MarkerHeight = m_MarkerHeight;
    Target.m_Symbol = kSymbol;
    Target.m_bStaysAfterUse = true;
    Target.m_bHasFourSides = true;
    ActionTargets::GetInstance().Add(Target);
}

/** @brief Which way somebody looks who stands before the nearest side of it. */
static CVector FindDirection(const CMatrix& Box, const CVector& From) noexcept
{
    const CVector Way = Box.GetColumn(tp::K_MATH::kTranslationColumn) - From;
    const CVector Ahead = Box.GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Left = Box.GetColumn(tp::K_MATH::kLeftColumn);
    const float AlongAhead = tp::K_MATH::DotProduct(Way, Ahead);
    const float AlongLeft = tp::K_MATH::DotProduct(Way, Left);

    if (std::fabs(AlongAhead) >= std::fabs(AlongLeft))
    {
        return AlongAhead >= 0.0f ? Ahead : Ahead * -1.0f;
    }

    return AlongLeft >= 0.0f ? Left : Left * -1.0f;
}

std::optional<CMatrix> CActorBox::FindStand(const snow::ActorPlayable& Player) const
{
    static constexpr float kBefore = 0.5f;     // 0x141300318, metres from its side
    static constexpr float kFartherOff = 0.3f; // 0x140ACE430: so much more needs to be free than the way there
    static constexpr float kFlat = 0.05f;      // of the way between the two, up or down
    static constexpr float kAbove = 1.0f;
    static constexpr float kDepth = 1.0f;

    const CVector From = Player.GetPosition();
    const CVector Way = GetPosition() - From;

    if (!tp::K_MATH::HasLength(Way) || std::fabs(tp::K_MATH::Normalize(Way).m_Y) > kFlat)
    {
        return std::nullopt;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector Ahead = FindDirection(GetMatrix(), From);
    const CVector Place = GetPosition() - Ahead * (m_HalfEdge + kBefore);
    const CVector ToStand = Place - From;
    const float Distance = tp::K_MATH::GetLength(ToStand);

    if (Distance > 0.0f)
    {
        const CollisionHit Between =
            World.CheckRay(Player.GetWaist(), ToStand * (1.0f / Distance), Distance + kFartherOff, Player.GetWallGroups());

        // Ours: its own model is wider here than retail's shape for it, whom the ray could touch from the side.
        const bool IsItself = Between.m_bHit && CActor::Find({ Between.m_Owner.m_Index, Between.m_Owner.m_Serial }) == this;

        if (Between.m_bHit && !IsItself)
        {
            return std::nullopt;
        }
    }

    if (!World.CheckFloor(Place, kAbove, kDepth).m_bHit)
    {
        return std::nullopt;
    }

    CMatrix Stand = tp::K_MATH::MakeRotationY(CCamera::GetYawOf(Ahead));
    Stand.SetColumn(tp::K_MATH::kTranslationColumn, Place);

    return Stand;
}

bool CActorBox::BeginStep(const snow::ActorPlayable& Player, bool IsPushed, bool IsFirst)
{
    static constexpr const char* kMotions[2][2] = { { "_boxPull_lp", "_boxPull_st" }, { "_boxPush_lp", "_boxPush_st" } };
    static constexpr float kOverGround = 0.1f;  // 0x140AF7580
    static constexpr float kLessWide = 0.05f;   // than it is
    static constexpr float kBeside = 0.2f;      // 0x140AF7640, on both sides of its middle
    static constexpr float kPart = 0.9f;        // of the step has to be free
    static constexpr uint32_t kSolid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall); // 3

    if (m_bIsLocked || !GetMotion().IsCreated())
    {
        return false;
    }

    const int32_t Motion = GetMotion().Find(kMotions[IsPushed ? 1 : 0][IsFirst ? 1 : 0]);

    if (Motion == tp::mot::MotionPackages::kNoMotion)
    {
        return false;
    }

    // Pushed it needs a metre before it; pulled there has to be one behind the player.
    const CVector Ahead = Player.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Left = Player.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    const CVector From = GetPosition() + CVector{ 0.0f, kOverGround, 0.0f };
    const float Length = (kStep + m_HalfEdge) * kPart;
    const CVector To = IsPushed ? From + Ahead * Length : From - Ahead * (Length + kStep);

    CollisionWorld& World = CollisionWorld::GetInstance();
    SetCollisionEnabled(false);
    bool IsFree = true;

    for (const float Aside : { -kBeside, kBeside, m_HalfEdge - kLessWide, kLessWide - m_HalfEdge })
    {
        IsFree = IsFree && !World.CheckLine(From, To + Left * Aside, kSolid).m_bHit;
    }

    SetCollisionEnabled(HasCollision());

    if (!IsFree)
    {
        return false;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Play(0, Order);

    return true;
}

void CActorBox::TellScript(const char* pFunction) const
{
    const CVector Place = GetPosition();
    ScriptValues Arguments;
    Arguments.Add(ScriptScenes::GetInstance().FindNumber(*this));
    Arguments.Add(Place.m_X);
    Arguments.Add(Place.m_Y);
    Arguments.Add(Place.m_Z);
    ScriptCallbacks::GetInstance().Request(pFunction, &Arguments);
}

void CActorBox::SetHeld(bool IsHeld)
{
    SetUsable(!IsHeld);
    TellScript(IsHeld ? "PlayerHoldBox" : "PlayerReleaseBox");

    if (IsHeld)
    {
        m_bWaitsForCamera = false;
        SetHasCollision(false);
    }
    else
    {
        SetScraping(false);
        m_bWaitsForCamera = true;
    }
}

void CActorBox::SetScraping(bool IsScraping)
{
    static constexpr uint32_t kSound = 88068;
    static constexpr float kFadeSeconds = 0.1f;

    CAudioMan& Audio = CAudioMan::GetInstance();

    if (IsScraping)
    {
        const CVector Place = GetPosition();
        m_Scraping = Audio.PlaySe(GetSound(kSound), &Place);
    }
    else
    {
        Audio.Stop(m_Scraping, kFadeSeconds);
        m_Scraping = {};
    }
}

int32_t CActorBox::HandleMessage(const ActorMessage& Message)
{
    static constexpr int32_t kSetUsable = 52; // of _ControlBox
    static constexpr int32_t kSetUseless = 53;

    switch (Message.m_Number)
    {
    case ActorMessage::kUsed:
        return Message.m_pFrom != nullptr ? Message.m_pFrom->HandleMessage({ ActorMessage::kHoldsBox, this }) : 0;

    case kSetUsable:
    case kSetUseless:
        SetUsable(Message.m_Number == kSetUsable);
        return 1;

    default:
        return CActorModelBase::HandleMessage(Message);
    }
}

int32_t CActorBox::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kSetUsable = 425;
    static constexpr int32_t kLock = 426;

    if (Number == kSetUsable)
    {
        SetUsable(Value != 0);
    }
    else if (Number == kLock)
    {
        m_bIsLocked = true;
        SetUsable(false);
    }

    return 0;
}

void CActorBox::PrepareExecute(float Seconds)
{
    CActorModelBase::PrepareExecute(Seconds);

    if (m_bWaitsForCamera)
    {
        const CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);

        if (tp::K_MATH::GetLength(GetWaist() - Camera) > 2.0f * m_HalfEdge)
        {
            m_bWaitsForCamera = false;
            SetHasCollision(true);
        }
    }

    if (m_Scraping)
    {
        CAudioMan::GetInstance().SetPosition(m_Scraping, GetPosition());
    }
}
