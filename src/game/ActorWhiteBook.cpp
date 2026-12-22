#include "game/ActorWhiteBook.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <span>
#include <vector>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CollisionWorld.h"
#include "game/GameProgress.h"
#include "game/GameRandom.h"
#include "game/SnowEffectMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::kForwardColumn;
using tp::K_MATH::kLeftColumn;
using tp::K_MATH::kTranslationColumn;
using tp::K_MATH::kUpColumn;
using tp::mot::MotionChannel;
using tp::mot::MotionPlayer;

namespace snow
{

static constexpr const char* kClosed = "_idleClose_lp";
static constexpr float kBlendFrames = 8.0f;
static constexpr CVector kNoRates = { 1.0f, 1.0f, 1.0f };

/** @brief 0x1406DBD30 (read): the angle of a direction about the axis that points up. */
static float GetYawOf(const CVector& Direction) noexcept { return atan2f(Direction.m_X, Direction.m_Z); }

/** @brief Value between From and To: 0 at the one or before it, 1 at the other or behind it. */
static float GetShare(float Value, float From, float To) noexcept
{
    return Value <= From ? 0.0f : Value < To ? std::clamp((Value - From) / (To - From), 0.0f, 1.0f) : 1.0f;
}

template <typename T, typename Damped>
static void SetAtRest(Damped& Which, const T& Value) noexcept
{
    Which.m_Value = Value;
    Which.m_Goal = Value;
}

ActorWhiteBook::ActorWhiteBook(void)
{
    static constexpr float kEagernessRate = 0.05f;
    static constexpr float kRigidStep = 0.05f;

    SetAtRest(m_Eagerness, 1.0f);
    m_Eagerness.m_Rate = kEagernessRate;
    m_RigidRate.m_Step = kRigidStep;
    SetShown(false);
}

void ActorWhiteBook::OnModelSet(void)
{
    static constexpr float kYawRate = 0.25f;

    SetAtRest(m_Yaw, GetYawOf(GetMatrix().GetColumn(kForwardColumn)));
    m_Yaw.m_Rate = kYawRate;
    SetAtRest(m_Goal, GetPosition());
    SetAtRest(m_Position, GetPosition());
    m_bKeepsSide = false;
    m_bWithEffect = false;
    SetMode(Mode::New, false);
}

void ActorWhiteBook::Follow(const CActor& Owner)
{
    m_Owner = Owner.GetHandle();
    m_ForcedPresence.reset();
    m_bWithEffect = false;
    m_bKeepsSide = false;
    ChooseSet(nullptr);
    SetMode(Mode::Placed, false);
}

bool ActorWhiteBook::IsPresent(void) const noexcept
{
    if (CEventMan::GetInstance().IsRunning())
    {
        return m_bIsInScene;
    }

    if (m_ForcedPresence)
    {
        return *m_ForcedPresence;
    }

    const CActor* const pOwner = CActor::Find(m_Owner);

    return (pOwner == nullptr || pOwner->IsShown()) && GameProgress::GetInstance().GetData().m_bHasWhiteBook != 0;
}

void ActorWhiteBook::ShowInScene(const CActor* pWho, Side Where, bool WithEffect)
{
    if (!CEventMan::GetInstance().IsRunning())
    {
        return;
    }

    SetMode(Mode::Follows, WithEffect);
    m_SceneOwner = pWho != nullptr ? pWho->GetHandle() : CActor::Handle();
    m_Side = Where;
    m_bIsInScene = true;
    m_bIsPlacedAnew = true;
}

void ActorWhiteBook::SetInScene(bool Value) noexcept
{
    m_bIsInScene = Value;

    // Else it would be seen for one more frame, in the next cut.
    if (!Value && CEventMan::GetInstance().IsRunning())
    {
        SetShown(false);
    }
}

const CActor* ActorWhiteBook::FindOwner(void) const noexcept
{
    const CActor* const pInScene = CEventMan::GetInstance().IsRunning() ? CActor::Find(m_SceneOwner) : nullptr;

    return pInScene != nullptr ? pInScene : CActor::Find(m_Owner);
}

void ActorWhiteBook::ForcePresence(std::optional<bool> Value, bool WithEffect) noexcept
{
    m_ForcedPresence = Value;
    m_bWithEffect = WithEffect;
}

void ActorWhiteBook::SetMode(Mode Next, bool WithEffect)
{
    if (Next == Mode::Placed && !IsPresent())
    {
        SetMode(Mode::Away, false);
        return;
    }

    if (Next == Mode::Totters)
    {
        capgras::NotBuilt(0x14063B600, "the book when it cannot fly any more");
        return;
    }

    const Mode Before = m_Mode;
    m_Mode = Next;
    m_IdleTime = 0.0f;
    m_pEffect = nullptr;
    SetShown(Next != Mode::New && Next != Mode::Placed && Next != Mode::Away);

    switch (Next)
    {
    case Mode::New:
    case Mode::Placed:
        PlayMotion(kClosed, true, false, 0.0f, 0.0f);
        SetMotionSpeed(1.0f);
        break;

    case Mode::Follows:
        PlayMotion(kClosed, true, true, kBlendFrames, 0.0f);
        SetMotionSpeed(1.0f);
        m_Side = Before != Mode::Acts ? Side::Nearer : m_Side;
        m_pEffect = WithEffect && m_pSpec != nullptr ? &m_pSpec->m_Appears : nullptr;
        break;

    case Mode::Magic:
        if (Before != Mode::Magic)
        {
            PlayMotion("_mag_lp", true, false, kBlendFrames, 0.0f);
            SetMotionSpeed(1.0f);
        }

        m_Side = WithEffect ? m_Side : Side::Nearer;
        capgras::NotBuilt(0x14063AAA0, "the light of the book while a spell is prepared");
        break;

    case Mode::Open:
        PlayMotion("_idleOpen_lp", true, false, kBlendFrames, 0.0f);
        SetMotionSpeed(1.0f);
        break;

    case Mode::Acts:
        PlayMotion(kClosed, true, true, kBlendFrames, 0.0f);
        break;

    default:
        m_pEffect = WithEffect && m_pSpec != nullptr ? &m_pSpec->m_Vanishes : nullptr;
        break;
    }
}

void ActorWhiteBook::ReturnToPlayer(void)
{
    if (m_Mode != Mode::Away && m_Mode != Mode::Follows)
    {
        SetMode(Mode::Follows, false);
        m_pSetOfMagic = nullptr;
    }
}

const BookLocationSet* ActorWhiteBook::FindSet(const char* Name) const noexcept
{
    if (m_pSpec == nullptr || Name == nullptr)
    {
        return nullptr;
    }

    const std::span<const BookLocationSet> Sets(m_pSpec->m_Sets.Get(), m_pSpec->m_SetCount);
    const uint32_t Hash = tp::fnd::HashText(Name);
    const auto Found = std::find_if(Sets.begin(), Sets.end(), [Hash](const BookLocationSet& Set) { return Set.m_Name.m_Hash == Hash; });

    return Found != Sets.end() ? &*Found : nullptr;
}

void ActorWhiteBook::SetPlaceOfMagic(const char* SetName, const CVector& Direction) noexcept
{
    m_pSetOfMagic = SetName != nullptr ? FindSet(SetName) : nullptr;
    m_WayOfMagic = { Direction.m_X, 0.0f, Direction.m_Z };
}

void ActorWhiteBook::ChooseSet(const char* Name) noexcept
{
    const BookLocationSet* const pFound = FindSet(Name);

    // A name that is not there changes nothing.
    if (pFound != nullptr || Name == nullptr || *Name == '\0')
    {
        m_pSet = pFound;
    }
}

const BookLocation* ActorWhiteBook::FindLocation(void) const noexcept
{
    if (m_Mode == Mode::Acts && m_pLedPlace != nullptr)
    {
        return m_pLedPlace;
    }

    const BookLocationSet* const pSet = m_pSetOfMagic != nullptr ? m_pSetOfMagic : m_pSet != nullptr ? m_pSet : FindSet(m_pSpec != nullptr ? m_pSpec->m_DefaultSet.Get() : nullptr);

    return pSet != nullptr ? &pSet->m_ByShooting[std::min<size_t>(m_ShootingMode, BookLocationSet::kShootingModes - 1)] : nullptr;
}

void ActorWhiteBook::Lead(const BookLocation* pPlace, const CVector& Angles)
{
    if (pPlace != nullptr && (!IsPresent() || m_Mode != Mode::Follows))
    {
        return;
    }

    m_pLedPlace = pPlace;
    m_LedTurn = tp::K_MATH::MakeRotationZ(Angles.m_Z) * tp::K_MATH::MakeRotationY(Angles.m_Y) * tp::K_MATH::MakeRotationX(Angles.m_X);

    if (pPlace != nullptr)
    {
        SetMode(Mode::Acts, false);
    }
}

void ActorWhiteBook::LimitWay(const CMatrix& Axes, const CVector& Rates) noexcept
{
    if (IsPresent() && m_Mode == Mode::Follows)
    {
        m_LimitAxes = Axes;
        m_WayRates = Rates;
    }
}

/** @brief What follows the character's name in that of a motion. */
static const char* GetEndOf(const char* Name) noexcept
{
    const char* const pMark = strchr(Name, '_');

    return pMark != nullptr ? pMark : Name;
}

bool ActorWhiteBook::PlayMotion(const char* Name, bool Loops, bool OnlyIfOther, float BlendFrames, float StartFrame)
{
    static constexpr float kSecondsPerFrame = 1.0f / kFramesPerSecond;

    m_NextMotion.reset();
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);

    if (pChannel == nullptr || Name == nullptr)
    {
        return false;
    }

    const tp::mot::MotionPackages& Motions = GetMotion().GetMotions();

    for (int32_t Index = 0; Index < Motions.GetCount(); ++Index)
    {
        const std::string Known = Motions.GetName(Index);

        if (Known.empty() || (_stricmp(Name, Known.c_str()) != 0 && _stricmp(GetEndOf(Name), GetEndOf(Known.c_str())) != 0))
        {
            continue;
        }

        if (const MotionPlayer* const pNow = pChannel->GetCurrent(); OnlyIfOther && pNow != nullptr && pNow->GetMotion() == Index)
        {
            return true;
        }

        tp::mot::MotionOrder Order;
        Order.m_Motion = Index;
        Order.m_BlendTime = BlendFrames * kSecondsPerFrame;
        Order.m_bLoops = Loops || Motions.Get(Index).Loops();
        Order.m_Frame = StartFrame;

        return Play(0, Order);
    }

    return false;
}

void ActorWhiteBook::QueueMotion(const char* Name, float BlendFrames, float BlendCurve)
{
    m_NextMotion = QueuedMotion{ Name, BlendFrames, BlendCurve };
}

void ActorWhiteBook::PlayQueuedMotion(void)
{
    if (!m_NextMotion || !HasMotionEnded())
    {
        return;
    }

    const QueuedMotion Next = *m_NextMotion;
    PlayMotion(Next.m_Name.c_str(), true, false, Next.m_BlendFrames, 0.0f);
    SetMotionSpeed(1.0f);

    // For the motions after this one.
    if (MotionChannel* const pChannel = GetMotion().GetChannel(0))
    {
        pChannel->SetFadeCurve(Next.m_BlendCurve);
    }
}

void ActorWhiteBook::SetMotionSpeed(float Speed) noexcept
{
    if (MotionChannel* const pChannel = GetMotion().GetChannel(0))
    {
        pChannel->SetSpeed(Speed);
    }
}

bool ActorWhiteBook::HasMotionEnded(void) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);

    return pChannel != nullptr && pChannel->HasEnded();
}

bool ActorWhiteBook::IsMotionAt(float Frame) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr && (pPlayer->GetFrame() >= Frame || pChannel->HasEnded());
}

bool ActorWhiteBook::IsMotionLooping(void) const noexcept
{
    const MotionChannel* const pChannel = GetMotion().GetChannel(0);
    const MotionPlayer* const pPlayer = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;

    return pPlayer != nullptr && pPlayer->IsLooping();
}

CVector ActorWhiteBook::GetLookPlace(void) const noexcept { return GetBonePlace(FindBone("base")).GetColumn(kTranslationColumn); }

void ActorWhiteBook::PrepareExecute(float Seconds)
{
    if (!IsDead())
    {
        if (!IsPresent() && m_Mode != Mode::Away)
        {
            const bool WithEffect = IsShown() && m_bWithEffect;
            m_bWithEffect = false;
            SetMode(Mode::Away, WithEffect);
        }

        PlayQueuedMotion();
    }

    CActorModelBase::PrepareExecute(Seconds);
}

bool ActorWhiteBook::ExecuteSecond(float /*Seconds*/)
{
    if (IsDead())
    {
        return false;
    }

    if (m_Mode != Mode::Away && m_Mode != Mode::New && CActor::Find(m_Owner) == nullptr)
    {
        SetMode(Mode::Away, false);
    }

    return true;
}

void ActorWhiteBook::UpdateModel(float Seconds)
{
    if (IsDead())
    {
        return;
    }

    Fly(Seconds);
    CActorModelBase::UpdateModel(Seconds);

    if (const char* const pEffect = m_pEffect != nullptr ? m_pEffect->m_Name.Get() : nullptr)
    {
        SnowEffectMan::GetInstance().Create(pEffect, GetMatrix());
    }

    m_pEffect = nullptr;
}

CMatrix ActorWhiteBook::GetBase(const CActor& Owner) const noexcept
{
    // The waist is that of the player, whoever stands in for them.
    const CActor* const pPlayer = CActor::Find(m_Owner);
    CMatrix Base = Owner.GetMatrix();
    const CVector Waist = tp::K_MATH::Transform(Base, (pPlayer != nullptr ? *pPlayer : Owner).GetWaistOffset());

    if (m_pSetOfMagic != nullptr && tp::K_MATH::GetLength(m_WayOfMagic) > 0.0f)
    {
        Base = tp::K_MATH::MakeRotationY(std::atan2(m_WayOfMagic.m_X, m_WayOfMagic.m_Z));
    }

    Base.SetColumn(kTranslationColumn, Waist);

    return Base;
}

CVector ActorWhiteBook::GetWayTo(const BookLocation& Location, Side Where) const noexcept
{
    static constexpr float kBehindOnLadder = -0.5f; // metres

    const auto* const pPlayer = dynamic_cast<const ActorPlayable*>(Find(m_Owner));
    const float Further = pPlayer != nullptr && pPlayer->IsHeldByLadder() ? kBehindOnLadder : 0.0f;

    if (Where == Side::Above)
    {
        return { Location.m_Above[0], Location.m_Above[1], Location.m_Above[2] + Further };
    }

    return { Where == Side::Right ? -Location.m_Beside[0] : Location.m_Beside[0], Location.m_Beside[1], Location.m_Beside[2] + Further };
}

bool ActorWhiteBook::IsFree(const CVector& Waist, const CVector& Place) const
{
    static constexpr uint32_t kWalls = ToMask(CollisionGroup::Wall);

    CollisionWorld& World = CollisionWorld::GetInstance();

    return !World.CheckLine(Waist, Place, kWalls).m_bHit &&
           (m_pSpec == nullptr || !World.CheckSphere(Place, m_pSpec->m_Radius, kWalls).m_bHit);
}

bool ActorWhiteBook::IsInTheWay(const CVector& Waist, const CVector& Place) const noexcept
{
    static constexpr float kAspect = 16.0f / 9.0f; // in retail out of the matrix of the picture
    static constexpr float kLeastDistance = 0.00001f;

    if (m_pSpec == nullptr)
    {
        return false;
    }

    const CMatrix Camera = CameraManager::GetInstance().GetMatrix();
    const CVector Eye = Camera.GetColumn(kTranslationColumn);
    const CVector ToCamera = tp::K_MATH::Normalize({ Eye.m_X - Waist.m_X, 0.0f, Eye.m_Z - Waist.m_Z });
    const CVector ToPlace = tp::K_MATH::Normalize(Place - Waist);

    if (acosf(std::clamp(tp::K_MATH::Dot(ToCamera, ToPlace), -1.0f, 1.0f)) > m_pSpec->m_ViewAngle * 0.5f)
    {
        return false;
    }

    const float Zoom = 1.0f / (tanf(CameraManager::GetInstance().GetState().m_VerticalFieldOfView * 0.5f) * kAspect);
    const auto GetInPicture = [&](const CVector& Where)
    {
        const CVector Way = Where - Eye;

        return tp::K_MATH::Dot(Camera.GetColumn(kLeftColumn), Way) * Zoom / tp::K_MATH::Dot(Camera.GetColumn(kForwardColumn), Way);
    };

    if (fabsf(GetInPicture(Place) - GetInPicture(Waist) * m_pSpec->m_PlayerShare) > m_pSpec->m_MiddleOfPicture * 0.5f)
    {
        return false;
    }

    const float Distance = tp::K_MATH::GetLength(Place - Eye);

    return Distance <= kLeastDistance || m_pSpec->m_Width * Zoom / Distance >= m_pSpec->m_WidthInPicture;
}

ActorWhiteBook::Side ActorWhiteBook::ChooseSide(const CMatrix& Base, const BookLocation& Location, Side Now) const
{
    const CVector Waist = Base.GetColumn(kTranslationColumn);
    const auto GetPlace = [&](Side Where) { return tp::K_MATH::Transform(Base, GetWayTo(Location, Where)); };

    if (Now == Side::Above)
    {
        const CVector Left = GetPlace(Side::Left);
        const CVector Right = GetPlace(Side::Right);
        const bool IsLeftFree = IsFree(Waist, Left);
        const bool IsRightFree = IsFree(Waist, Right);

        if (IsLeftFree && IsRightFree)
        {
            return tp::K_MATH::GetLength(Right - GetPosition()) < tp::K_MATH::GetLength(Left - GetPosition()) ? Side::Right : Side::Left;
        }

        return IsLeftFree ? Side::Left : IsRightFree ? Side::Right : Now;
    }

    if (Now != Side::Left && Now != Side::Right)
    {
        return Now;
    }

    const Side Other = Now == Side::Left ? Side::Right : Side::Left;
    const CVector Here = GetPlace(Now);
    const CVector There = GetPlace(Other);

    if (!IsFree(Waist, Here))
    {
        return IsFree(Waist, There) ? Other : Side::Above;
    }

    return IsInTheWay(Waist, Here) && IsFree(Waist, There) && !IsInTheWay(Waist, There) ? Other : Now;
}

void ActorWhiteBook::PlaceAtGoal(void) noexcept
{
    SetAtRest(m_Position, m_Place.GetColumn(kTranslationColumn));
    SetAtRest(m_Yaw, GetYawOf(m_Place.GetColumn(kForwardColumn)));
}

void ActorWhiteBook::Appear(void)
{
    if (!IsPresent())
    {
        return;
    }

    PlaceAtGoal();
    const bool WithEffect = !IsShown() && m_bWithEffect;
    m_bWithEffect = false;
    SetMode(Mode::Follows, WithEffect);
}

void ActorWhiteBook::GoAfterPlace(const BookLocation& Location, const CVector& SwingingPlace, float Seconds) noexcept
{
    if (Location.m_bIsRigid != 0)
    {
        SetAtRest(m_Goal, m_Place.GetColumn(kTranslationColumn));
        m_RigidRate.m_Goal = 1.0f;
        m_RigidRate.m_Value = std::max(m_RigidRate.m_Value, Location.m_LeastRigidRate);
        m_RigidRate.Step(Seconds * kFramesPerSecond);
        m_Position.m_Goal = m_Goal.m_Goal;
        m_Position.m_Rate = m_RigidRate.m_Value;
        return;
    }

    m_Goal.m_Goal = SwingingPlace;
    m_Goal.Step(Seconds * kFramesPerSecond);

    const float Distance = tp::K_MATH::GetLength(m_Goal.m_Value - GetPosition());
    const float Eagerness = m_Eagerness.m_Value;

    // In a scene it never hurries.
    static constexpr float kLeastFarInScene = 3.0f; // metres
    static constexpr float kGreatestRateInScene = 0.2f;
    const bool IsInScene = CEventMan::GetInstance().IsRunning();
    const float Far = IsInScene ? std::max(Location.m_Far, kLeastFarInScene) : Location.m_Far;
    const float Fastest = IsInScene ? std::min(Location.m_GreatestRate, kGreatestRateInScene) : Location.m_GreatestRate;

    const float Greatest = std::max(Fastest * Eagerness, Location.m_LeastRate);
    const float Rate = (Greatest - Location.m_LeastRate) * GetShare(Distance, Location.m_Near, Far) + Location.m_LeastRate;

    m_Position.m_Goal = m_Goal.m_Goal;
    m_Position.m_Rate = Rate * Eagerness;
    SetAtRest(m_RigidRate, 0.0f);
}

void ActorWhiteBook::Turn(const BookLocation& Location, float Seconds) noexcept
{
    const Side Where = GetSide();
    const float Aside = Where == Side::Above ? Location.m_YawAbove : Where == Side::Right ? -Location.m_Yaw : Location.m_Yaw;

    m_Yaw.m_Goal = GetYawOf(m_Place.GetColumn(kForwardColumn)) + Aside;
    m_Yaw.m_Rate = m_Position.m_Rate;
    m_Yaw.Step(Seconds * kFramesPerSecond);

    CMatrix Turned = tp::K_MATH::MakeRotationY(m_Yaw.m_Value);
    Turned.SetColumn(kTranslationColumn, GetPosition());
    m_Matrix = Turned;
}

void ActorWhiteBook::Fly(float Seconds)
{
    const CActor* const pOwner = FindOwner();

    if (m_pSpec == nullptr || pOwner == nullptr)
    {
        return;
    }

    if (m_Mode == Mode::Acts && m_pLedPlace == nullptr)
    {
        SetMode(Mode::Follows, false);
    }

    const BookLocation* const pLocation = FindLocation();

    if (pLocation == nullptr)
    {
        return;
    }

    const CMatrix Base = GetBase(*pOwner);
    const bool IsLimited = m_WayRates.m_X != kNoRates.m_X || m_WayRates.m_Y != kNoRates.m_Y || m_WayRates.m_Z != kNoRates.m_Z;

    if (GetSide() == Side::Nearer)
    {
        const CVector Left = tp::K_MATH::Transform(Base, GetWayTo(*pLocation, Side::Left));
        const CVector Right = tp::K_MATH::Transform(Base, GetWayTo(*pLocation, Side::Right));
        m_Side = tp::K_MATH::GetLength(Right - GetPosition()) < tp::K_MATH::GetLength(Left - GetPosition()) ? Side::Right : Side::Left;
    }

    // In a scene it stays where the line has it (inferred).
    if (IsPresent() && !m_bIsInScene && !m_bKeepsSide && !IsLimited && pLocation->m_bChecks != 0)
    {
        const Side Before = GetSide();
        m_Side = ChooseSide(Base, *pLocation, Before);
        m_IdleTime = m_Side != Before ? 0.0f : m_IdleTime;
    }

    const CVector Way = GetWayTo(*pLocation, GetSide());
    m_Place = Base * (m_Mode == Mode::Acts && m_pLedPlace != nullptr ? m_LedTurn : CMatrix());
    m_Place.SetColumn(kTranslationColumn, tp::K_MATH::Transform(Base, Way));

    m_Way.m_Goal = Way;
    m_Way.Step(Seconds * kFramesPerSecond);

    if (std::exchange(m_bIsPlacedAnew, false))
    {
        SetAtRest(m_Way, Way);
        SetAtRest(m_Goal, m_Place.GetColumn(kTranslationColumn));
        PlaceAtGoal();
    }

    switch (m_Mode)
    {
    case Mode::Placed:
        PlaceAtGoal();
        SetMode(Mode::Follows, false);
        break;

    case Mode::Follows:
    case Mode::Magic:
    case Mode::Open:
    case Mode::Acts:
        GoAfterPlace(*pLocation, tp::K_MATH::Transform(Base, m_Way.m_Value), Seconds);
        break;

    case Mode::Away:
        Appear();
        break;

    default:
        break;
    }

    const CVector Before = m_Position.m_Value;
    m_Position.Step(Seconds * kFramesPerSecond);

    if (IsLimited)
    {
        const CVector Gone = m_Position.m_Value - Before;
        const CVector AlongLeft = m_LimitAxes.GetColumn(kLeftColumn);
        const CVector AlongUp = m_LimitAxes.GetColumn(kUpColumn);
        const CVector AlongForward = m_LimitAxes.GetColumn(kForwardColumn);

        m_Position.m_Value = Before + AlongLeft * (tp::K_MATH::Dot(AlongLeft, Gone) * m_WayRates.m_X) +
                             AlongUp * (tp::K_MATH::Dot(AlongUp, Gone) * m_WayRates.m_Y) +
                             AlongForward * (tp::K_MATH::Dot(AlongForward, Gone) * m_WayRates.m_Z);
        SetAtRest(m_Goal, m_Position.m_Value);
    }

    m_Eagerness.Step(Seconds * kFramesPerSecond);

    // Retail also works out an angle here, by how fast it goes, which nothing reads (+0x15168).
    SetWay(m_Position.m_Value - GetPosition());
    Turn(*pLocation, Seconds);
    IdleAbout(Seconds);
    ApplyWay();
}

void ActorWhiteBook::IdleAbout(float Seconds)
{
    static constexpr float kLongBlendFrames = 12.0f;
    static constexpr float kBlendCurve = 0.7f;

    if (!m_bMayIdle || !IsPresent() || m_Mode != Mode::Follows || !IsMotionLooping())
    {
        m_IdleTime = 0.0f;
        return;
    }

    m_IdleTime += Seconds;

    if (m_IdleTime < m_pSpec->m_IdleSeconds)
    {
        return;
    }

    // Any of them but the last one.
    std::vector<const char*> Names;

    for (const tp::fnd::RelPtr<char>& Name : std::span(m_pSpec->m_IdleMotions.Get(), m_pSpec->m_IdleCount))
    {
        if (Name.Get() != nullptr && m_IdleMotion != Name.Get())
        {
            Names.push_back(Name.Get());
        }
    }

    if (!Names.empty())
    {
        m_IdleMotion = Names[static_cast<size_t>(GameRandom::Get()) % Names.size()];
        PlayMotion(m_IdleMotion.c_str(), false, false, kBlendFrames, 0.0f);
        QueueMotion(kClosed, kLongBlendFrames, kBlendCurve);
    }

    m_IdleTime = 0.0f;
}

} // namespace snow
