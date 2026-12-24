#include "game/ActionMagic.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/BlackLance.h"
#include "game/BulletMan.h"
#include "game/CCamera.h"
#include "game/CPlayerParam.h"
#include "game/CollisionWorld.h"
#include "game/PlayableManager.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

static CPlayerParam* FindNumbers(const ActorPlayable& Player) { return dynamic_cast<CPlayerParam*>(Player.GetParameters()); }

void ActionMagicBase::End(void)
{
    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook(); pBook != nullptr && m_State != State::Ends)
    {
        pBook->ReturnToPlayer();
    }
}

int32_t ActionMagicBase::CountSteps(const MagicHead* pHead, float Seconds, int32_t Most) noexcept
{
    if (pHead == nullptr || pHead->m_StepSeconds <= 0.0f)
    {
        return 0;
    }

    const int32_t Limit = Most >= 0 ? std::min(Most, pHead->m_Steps) : pHead->m_Steps;

    return std::min(static_cast<int32_t>(Seconds / pHead->m_StepSeconds), Limit);
}

void ActionMagicBase::Update(float Seconds)
{
    const CPlayerParam* const pNumbers = FindNumbers(m_Player);

    if (m_State != State::Held || !m_bCharges || pNumbers == nullptr || m_pHead == nullptr)
    {
        return;
    }

    const bool IsDown = m_Player.GetWishButton(m_Wish, true).m_bHeld;
    m_HeldSeconds += IsDown ? Seconds : 0.0f;

    if (m_bIsPausing)
    {
        m_bIsHasty = m_bIsHasty || !IsDown;
        m_bCharges = IsDown;

        return;
    }

    if (!IsDown || pNumbers->GetMagic() - m_SetAside < m_pHead->m_StepCost)
    {
        return;
    }

    const int32_t Before = GetSteps();
    m_ChargeSeconds += Seconds;
    const int32_t Now = GetSteps();

    if (Now > Before)
    {
        OnStep(Now >= m_pHead->m_Steps);
    }
}

bool ActionMagicBase::IsQuick(void) const noexcept
{
    return m_bIsPausing || (m_pHead != nullptr && m_pHead->m_PauseSeconds > 0.0f && m_pHead->m_PauseSeconds >= m_HeldSeconds);
}

void ActionMagicBase::OnStep(bool /*IsLast*/)
{
    if (m_SetAside > 0.0f)
    {
        m_SetAside += m_pHead->m_StepCost;
    }
}

void ActionMagicBase::LastUpdate(void)
{
    // The button is still down after the pause: once more.
    if (m_State == State::Held && m_bIsPausing && (m_pHead == nullptr || m_pHead->m_PauseSeconds < m_HeldSeconds) &&
        m_Player.GetWishButton(m_Wish, true).m_bHeld)
    {
        SetState(State::Held);
    }
}

void ActionMagicBase::SetState(State Next)
{
    m_Before = m_State;
    m_State = Next;

    if (Next == State::Held)
    {
        m_ChargeSeconds = 0.0f;
        m_bIsPausing = false;

        if (m_Before != State::Held)
        {
            m_HeldSeconds = 0.0f;
            m_bIsPausing = m_pHead != nullptr && m_pHead->m_PauseSeconds > 0.0f;
        }
    }
    else if (Next == State::LetGo)
    {
        Pay(m_SetAside);
        m_SetAside = 0.0f;
    }
    else
    {
        m_SetAside = 0.0f;
    }
}

void ActionMagicBase::OnMessage(uint8_t Message, float /*Value*/)
{
    if (Message == Message_Shoot && m_State == State::LetGo)
    {
        SetState(State::Shoots);
    }
}

void ActionMagicBase::Pay(float Cost) const
{
    if (CPlayerParam* const pNumbers = FindNumbers(m_Player))
    {
        pNumbers->SetMagic(pNumbers->GetMagic() - Cost);
    }
}

float ActionMagicBase::GetStrength(float Share) const
{
    const CPlayerParam* const pNumbers = FindNumbers(m_Player);

    return pNumbers != nullptr ? static_cast<float>(pNumbers->GetMagicAttack_maybe()) * Share : 0.0f;
}

ActionMagicBlackBullet::ActionMagicBlackBullet(ActorPlayable& Player) noexcept : ActionMagicBase(Player, Wish::FirstMagic)
{
    // In 0x140567F60 (read), for 1/60 s.
    m_Pitch.m_Rate = 0.17f;
    m_Yaw.m_Rate = 0.25f;
}

bool ActionMagicBlackBullet::Begin(void)
{
    const MagicSpecPackage* const pPackage = PlayableManager::GetInstance().FindMagicSpec();

    if (pPackage == nullptr)
    {
        return false;
    }

    m_pSpec = &pPackage->m_Blast;
    m_pHead = &m_pSpec->m_Head;
    SetState(State::Held);

    return true;
}

void ActionMagicBlackBullet::SetState(State Next)
{
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    switch (Next)
    {
    case State::Held:
        m_bHasShot = false;
        m_Seconds = 0.0f;

        if (pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Magic, false);
        }

        break;

    case State::LetGo:
        m_bHasShot = false;
        break;

    case State::Shoots:
        m_bHasShot = false;
        m_Seconds = m_pSpec->m_Head.m_ShootSeconds;

        if (pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Open, false);
        }

        break;

    case State::Ends:
        if (pBook != nullptr)
        {
            pBook->ReturnToPlayer();
        }

        break;

    default:
        break;
    }

    ActionMagicBase::SetState(Next);
}

void ActionMagicBlackBullet::OnStep(bool /*IsLast*/)
{
    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook())
    {
        pBook->SetMode(ActorWhiteBook::Mode::Magic, true);
    }
}

void ActionMagicBlackBullet::OnMessage(uint8_t Message, float Value)
{
    // Out of an action it is a plain one, however long the button was down.
    const bool HasShot = Message == Message_Shoot && GetState() == State::LetGo;

    ActionMagicBase::OnMessage(Message, Value);
    m_bHasShot = m_bHasShot || HasShot;
}

void ActionMagicBlackBullet::LastUpdate(void)
{
    ActionMagicBase::LastUpdate();

    // 0x140567BE0 and 0x1406B4AF0 (read): the places stay level, and only the book itself looks up or down.
    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook(); pBook != nullptr && !m_bIsOver && GetState() != State::Ends)
    {
        const CVector Way = m_Muzzle.GetColumn(tp::K_MATH::kForwardColumn);
        const CVector Level = { Way.m_X, 0.0f, Way.m_Z };

        pBook->SetPlaceOfMagic(m_pSpec->m_Head.m_Place.Get(), Level, Way.m_Y < 0.0f && !m_Player.LooksDownWithShots() ? Level : Way);
    }
}

void ActionMagicBlackBullet::Update(float Seconds)
{
    ActionMagicBase::Update(Seconds);

    if (PlayableManager::GetInstance().GetBook() == nullptr)
    {
        m_bIsOver = true;
    }

    if (m_bIsOver)
    {
        return;
    }

    switch (GetState())
    {
    case State::Held:
        // Between blows it only charges.
        if (IsHasty())
        {
            break;
        }

        Aim(Seconds);

        if (!m_bHasShot)
        {
            Shoot(true);
            m_Seconds = m_pSpec->m_FirstSeconds;
            m_bHasShot = true;
        }
        else if (m_Seconds > 0.0f)
        {
            m_Seconds -= Seconds;
        }
        else
        {
            Shoot(false);
            m_Seconds = m_pSpec->m_NextSeconds;
        }

        break;

    case State::Shoots:
        Aim(Seconds);

        if (!m_bHasShot && GetSteps() > 0)
        {
            ShootCharged();
        }

        m_bHasShot = true;
        m_Seconds -= Seconds;
        m_bIsOver = m_Seconds <= 0.0f;
        break;

    case State::Ends:
        m_bIsOver = true;
        break;

    default:
        break;
    }
}

CVector ActionMagicBase::GetAnglesOf(const CVector& Direction) noexcept
{
    return { std::atan2(-Direction.m_Y, std::hypot(Direction.m_X, Direction.m_Z)), std::atan2(Direction.m_X, Direction.m_Z), 0.0f };
}

float ActionMagicBlackBullet::GetGroundReach(const GroundReach& Reach, float Pitch) noexcept
{
    const float Share = std::clamp((Pitch - Reach.m_Pitches[0]) / (Reach.m_Pitches[1] - Reach.m_Pitches[0]), 0.0f, 1.0f);

    return (Reach.m_Metres[1] - Reach.m_Metres[0]) * Share + Reach.m_Metres[0];
}

float ActionMagicBlackBullet::LimitYaw(float Yaw, float Middle, float Most) noexcept
{
    const float Away = tp::mot::CDampRad::Wrap(Yaw - Middle);

    return std::fabs(Away) > Most ? tp::mot::CDampRad::Wrap(Middle + std::copysign(Most, Away)) : Yaw;
}

/** @brief Where the camera shows something: a ray through a point of the picture, up to a distance from From. 0x1405428B0 (read). */
static CVector FindPointInPicture(const CVector& From, const float (&Reticle)[2], float Range, bool StopsAtWalls)
{
    static constexpr float kAspect = 16.0f / 9.0f; // the picture's, whatever the window's
    static constexpr uint32_t kSolid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::Box); // 0x43

    const CameraManager& Cameras = CameraManager::GetInstance();
    const CMatrix& Camera = Cameras.GetMatrix();
    const float HalfHeight = std::tan(Cameras.GetState().m_VerticalFieldOfView * 0.5f);
    const CVector Eye = Camera.GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Ray = tp::K_MATH::Normalize(Camera.GetColumn(tp::K_MATH::kForwardColumn) +
                                              Camera.GetColumn(tp::K_MATH::kUpColumn) * (Reticle[1] * HalfHeight) -
                                              Camera.GetColumn(tp::K_MATH::kLeftColumn) * (Reticle[0] * HalfHeight * kAspect));

    // Where the ray is nearest, and from there to the ball round From.
    const CVector Nearest = Eye + Ray * std::max(tp::K_MATH::Dot(From - Eye, Ray), 0.0f);
    const float Beside = std::min(tp::K_MATH::GetLength(Nearest - From), Range);
    const CVector Point = Nearest + Ray * std::sqrt(Range * Range - Beside * Beside);

    if (StopsAtWalls)
    {
        if (const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(Nearest, Point, kSolid); Hit.m_bHit)
        {
            return Hit.m_Point;
        }
    }

    return Point;
}

void ActionMagicBlackBullet::Aim(float Seconds)
{
    const ActorWhiteBook& Book = *PlayableManager::GetInstance().GetBook();
    const CVector From = Book.GetPlace().GetColumn(tp::K_MATH::kTranslationColumn);
    const TargetFinder& Targets = m_Player.GetTargetFinder();
    const TargetFinder::Target* const pTarget = Targets.IsLocked() ? Targets.GetBest() : nullptr;
    CVector Angles;

    if (pTarget != nullptr)
    {
        Angles = GetAnglesOf(tp::K_MATH::Normalize(pTarget->m_Place - From));
    }
    else
    {
        const CVector CameraWay = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
        const CVector Far = tp::K_MATH::Normalize(FindPointInPicture(From, m_pSpec->m_Reticle, m_pSpec->m_Range, false) - From);
        const float Down = GetAnglesOf(Far).m_X;
        CVector Way = tp::K_MATH::Normalize(FindPointInPicture(From, m_pSpec->m_Reticle, m_pSpec->m_Range, true) - From);

        // Not into the ground before the player's feet, but level over it. Not built: to somebody who stands there (0x140542E20).
        if (Down > 0.0f && CollisionWorld::GetInstance()
                               .CheckRay(From, Far, GetGroundReach(m_pSpec->m_Ground, Down), ToMask(CollisionGroup::Floor))
                               .m_bHit)
        {
            const CVector Level = tp::K_MATH::Normalize({ CameraWay.m_X, 0.0f, CameraWay.m_Z });
            const CVector Point = m_Player.GetPosition() + Level * m_pSpec->m_RangeOverGround;
            Way = tp::K_MATH::Normalize({ Point.m_X - From.m_X, 0.0f, Point.m_Z - From.m_Z });
        }

        Angles = GetAnglesOf(Way);
        Angles.m_Y = LimitYaw(Angles.m_Y, GetAnglesOf(CameraWay).m_Y, m_pSpec->m_MostYaw);
    }

    m_Pitch.m_Goal = Angles.m_X;
    m_Yaw.m_Goal = Angles.m_Y;

    if (!m_bHasAimed)
    {
        m_Pitch.m_Value = Angles.m_X;
        m_Yaw.m_Value = Angles.m_Y;
        m_bHasAimed = true;
    }

    // Retail takes one step in every frame, however short that is; here it goes by the time (a difference on purpose).
    m_Pitch.Step(Seconds * kFramesPerSecond);
    m_Yaw.Step(Seconds * kFramesPerSecond);

    m_Muzzle = tp::K_MATH::MakeRotationY(m_Yaw.m_Value) * tp::K_MATH::MakeRotationX(m_Pitch.m_Value);
    m_Muzzle.SetColumn(tp::K_MATH::kTranslationColumn, From);
    m_Muzzle.SetColumn(tp::K_MATH::kTranslationColumn,
                       tp::K_MATH::Transform(m_Muzzle, { m_pSpec->m_Muzzle[0], m_pSpec->m_Muzzle[1], m_pSpec->m_Muzzle[2] }));
}

void ActionMagicBlackBullet::Fire(int32_t Row, ShotNumber Number, int32_t Unknown28, const CMatrix& Place, const char* Effect)
{
    BulletOrder Order;
    Order.m_Number = static_cast<int32_t>(Number);
    Order.m_Endurance = 0;
    Order.m_Unknown28 = Unknown28;
    Order.m_bHasOwnTime = true;

    BulletAims Aims;
    const TargetFinder& Targets = m_Player.GetTargetFinder();
    const TargetFinder::Target* const pTarget = Targets.IsLocked() ? Targets.GetBest() : nullptr;

    if (const CActor* const pActor = pTarget != nullptr ? CActor::Find(pTarget->m_Actor) : nullptr)
    {
        Aims.Add(*pActor, pTarget->m_Ball + BulletAims::kFirstTargetPoint);
    }

    BulletShot Shot;
    Shot.m_Number = Row;
    Shot.m_Strength = GetStrength(m_pSpec->m_AttackShare);
    Shot.m_Shooter = m_Player.GetHandle();
    Shot.m_Place = Place;
    Shot.m_pAims = Aims.m_Count > 0 ? &Aims : nullptr;
    Shot.m_pOrder = &Order;
    BulletMan::GetInstance().Make(Shot);

    // At the book, moved as far as the muzzle is: slot 129 of it. Not built: the nearer it is to the camera, the paler.
    SnowEffectMan::GetInstance().Create(Effect, m_Muzzle);
}

void ActionMagicBlackBullet::Shoot(bool IsFirst)
{
    static constexpr int32_t kHasShot = 226; // to the scripts, for each shot. No other magic says it (measured)

    if (IsFirst)
    {
        Fire(m_pSpec->m_FirstShot, ShotNumber::First, m_pSpec->m_Unknown44[0], m_Muzzle, "efP_blackBullet1stShotMuzzle01");
        Pay(m_pSpec->m_Head.m_Cost);
    }
    else
    {
        Fire(m_pSpec->m_NextShot, ShotNumber::Next, m_pSpec->m_Unknown44[1], m_Muzzle, "efP_blackBulletMuzzle01");
        Pay(m_pSpec->m_Head.m_StepCost);
    }

    ScriptCallbacks::GetInstance().AnnounceMessage(kHasShot);
}

void ActionMagicBlackBullet::ShootCharged(void)
{
    const CMatrix Up = BulletMan::TurnAbout(m_Muzzle, tp::K_MATH::kLeftColumn, m_pSpec->m_ChargedPitch);

    Fire(m_pSpec->m_ChargedShot, ShotNumber::Charged, m_pSpec->m_Unknown44[2], Up, "efP_blackBulletChargeMuzzle01");
    Pay(m_pSpec->m_ChargedCost);
}

ActionMagicBlackLance::ActionMagicBlackLance(ActorPlayable& Player) noexcept
    : ActionMagicBase(Player, static_cast<Wish>(static_cast<int32_t>(Wish::FirstMagic) + 1))
{
    // In 0x14053D860 (read), for 1/60 s.
    m_Pitch.m_Rate = 0.13f;
    m_Yaw.m_Rate = 0.13f;
}

BlackLance* ActionMagicBlackLance::Find(const Waiting& Which) noexcept { return dynamic_cast<BlackLance*>(CActor::Find(Which.m_Lance)); }

bool ActionMagicBlackLance::Begin(void)
{
    const MagicSpecPackage* const pPackage = PlayableManager::GetInstance().FindMagicSpec();

    if (pPackage == nullptr || PlayableManager::GetInstance().GetBook() == nullptr)
    {
        return false;
    }

    m_pSpec = &pPackage->m_Lance;
    m_pHead = &m_pSpec->m_Head;
    SetState(State::Held);

    return true;
}

void ActionMagicBlackLance::End(void)
{
    DropLances();
    ActionMagicBase::End();
}

float ActionMagicBlackLance::GetAngle(const BlackLanceSpec& Spec, int32_t Index, bool IsRight, float Time) noexcept
{
    const float Waiting = static_cast<float>(Index) * Spec.m_Spread / static_cast<float>(kLast);
    const float Turned = Time >= 0.0f && Spec.m_SalvoSeconds > 0.0f ? Spec.m_Spread / Spec.m_SalvoSeconds * Time : 0.0f;
    const float Left = std::max(Waiting - Turned, 0.0f);

    return IsRight ? Left : -Left;
}

CMatrix ActionMagicBlackLance::GetPlace(const BlackLanceSpec& Spec, const CMatrix& Circle, float Angle) noexcept
{
    CMatrix Place = Circle * tp::K_MATH::MakeRotationZ(Spec.m_Roll) * tp::K_MATH::MakeRotationY(Angle);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Place, { 0.0f, 0.0f, -Spec.m_Radius }));

    return Place;
}

void ActionMagicBlackLance::MoveCircle(void)
{
    const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    if (pBook == nullptr)
    {
        return;
    }

    const auto& Center = m_pSpec->m_Center;
    m_Circle = tp::K_MATH::MakeRotationY(m_Yaw.m_Value) * tp::K_MATH::MakeRotationX(m_Pitch.m_Value);
    m_Circle.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(pBook->GetMatrix(), { Center[0], Center[1], Center[2] }));
}

void ActionMagicBlackLance::Aim(float Seconds)
{
    static constexpr float kMiddle[] = { 0.0f, 0.0f };

    // From the place of the one that flies next.
    const CVector From = GetPlace(*m_pSpec, m_Circle, 0.0f).GetColumn(tp::K_MATH::kTranslationColumn);
    const TargetFinder& Targets = m_Player.GetTargetFinder();
    const TargetFinder::Target* const pTarget = Targets.IsLocked() ? Targets.GetBest() : nullptr;

    if (pTarget != nullptr)
    {
        m_Direction = tp::K_MATH::Normalize(pTarget->m_Place - From);
    }
    else
    {
        // Not built: the marks that find somebody near the middle of the picture (0x140542E20).
        m_Direction = tp::K_MATH::Normalize(FindPointInPicture(From, kMiddle, m_pSpec->m_Range, true) - From);

        const bool IsOverGround = GetAnglesOf(m_Direction).m_X > 0.0f &&
                                  CollisionWorld::GetInstance()
                                      .CheckRay(From, m_Direction, m_pSpec->m_GroundReach, ToMask(CollisionGroup::Floor))
                                      .m_bHit;

        if (IsOverGround)
        {
            m_Direction = tp::K_MATH::Normalize({ m_Direction.m_X, 0.0f, m_Direction.m_Z });
        }
    }

    const CVector Angles = GetAnglesOf(m_Direction);
    m_Pitch.m_Goal = Angles.m_X;
    m_Yaw.m_Goal = Angles.m_Y;

    if (!m_bHasAimed)
    {
        m_Pitch.m_Value = Angles.m_X;
        m_Yaw.m_Value = Angles.m_Y;
        m_bHasAimed = true;
    }

    // Retail takes one step in every frame, however short that is; here it goes by the time (a difference on purpose).
    m_Pitch.Step(Seconds * kFramesPerSecond);
    m_Yaw.Step(Seconds * kFramesPerSecond);
}

void ActionMagicBlackLance::AddLance(void)
{
    if (m_Lances.size() > static_cast<size_t>(kLast))
    {
        return;
    }

    const CPlayerParam* const pNumbers = FindNumbers(m_Player);
    const int32_t Index = static_cast<int32_t>(m_Lances.size());
    AttackStrength Strength;

    if (pNumbers != nullptr)
    {
        Strength.m_Life = static_cast<int32_t>(std::lround(GetStrength(1.0f)));
        Strength.m_Endurance = pNumbers->GetMagicEnduranceAttack();
        Strength.m_Guard = pNumbers->GetMagicGuardAttack();
    }

    auto Lance = std::make_unique<BlackLance>(*m_pSpec, Strength);
    Lance->SetStart(GetPlace(*m_pSpec, m_Circle, GetAngle(*m_pSpec, Index, m_bIsRight, -1.0f)));
    Lance->SetShooter(m_Player.GetHandle());
    Lance->Begin();
    const CActor::Handle Made = Lance->GetHandle();

    if (BulletMan::GetInstance().Add(std::move(Lance)))
    {
        m_Lances.push_back({ Index, Made });
    }
}

void ActionMagicBlackLance::PlaceLances(void)
{
    const auto FliesNow = [this](const Waiting& Which)
    {
        BlackLance* const pLance = Find(Which);

        if (pLance == nullptr)
        {
            return true;
        }

        const float Angle = GetAngle(*m_pSpec, Which.m_Index, m_bIsRight, m_bFly ? m_FlyTime : -1.0f);
        CMatrix Place = GetPlace(*m_pSpec, m_Circle, Angle);

        if (!m_bFly || Angle != 0.0f)
        {
            pLance->Hover(Place);

            return false;
        }

        // From there to where the player aims, wherever the circle still looks.
        const CVector Angles = GetAnglesOf(m_Direction);
        const CVector From = Place.GetColumn(tp::K_MATH::kTranslationColumn);
        Place = tp::K_MATH::MakeRotationY(Angles.m_Y) * tp::K_MATH::MakeRotationX(Angles.m_X);
        Place.SetColumn(tp::K_MATH::kTranslationColumn, From);
        pLance->Hover(Place);
        pLance->LetGo();

        return true;
    };

    std::erase_if(m_Lances, FliesNow);
}

void ActionMagicBlackLance::DropLances(void)
{
    for (const Waiting& Which : m_Lances)
    {
        if (BlackLance* const pLance = Find(Which))
        {
            pLance->End();
        }
    }

    m_Lances.clear();
}

void ActionMagicBlackLance::SetState(State Next)
{
    const bool IsFirst = GetState() != State::Held;
    ActionMagicBase::SetState(Next);
    ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    if (Next == State::Held)
    {
        if (IsFirst)
        {
            SetAside();
        }

        if (IsFirst && pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Magic, false);
            pBook->SetPlaceOfMagic(m_pSpec->m_Head.m_Place.Get(),
                                   CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));
            m_bIsRight = pBook->GetSide() == ActorWhiteBook::Side::Right;
        }

        MoveCircle();
        Aim(kSecondsPerFrame);
        MoveCircle();

        if (!IsPausing())
        {
            AddLance();
        }
    }
    else if (Next == State::LetGo)
    {
        m_bFly = false;
        m_FlyTime = 0.0f;
        m_FlyRate = 1.0f;

        // One that was only touched has none yet.
        if (m_Lances.empty())
        {
            AddLance();
        }
    }
    else if (Next == State::Shoots)
    {
        m_Seconds = m_pSpec->m_Head.m_ShootSeconds;

        if (pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Open, false);
        }
    }
    else if (pBook != nullptr)
    {
        pBook->ReturnToPlayer();
    }
}

void ActionMagicBlackLance::OnStep(bool IsLast)
{
    AddLance();

    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook(); pBook != nullptr && IsLast)
    {
        pBook->SetMode(ActorWhiteBook::Mode::Magic, true);
    }

    ActionMagicBase::OnStep(IsLast);
}

void ActionMagicBlackLance::OnMessage(uint8_t Message, float Value)
{
    static constexpr int32_t kFlies = 222; // to the scripts

    if (GetState() == State::LetGo && Message == Message_Drop)
    {
        DropLances();
    }
    else if (GetState() == State::LetGo && Message == Message_Fly)
    {
        m_bFly = true;
        m_FlyRate = Value > 0.0f ? Value : 1.0f;
        ScriptCallbacks::GetInstance().AnnounceMessage(kFlies);
    }

    ActionMagicBase::OnMessage(Message, Value);
}

void ActionMagicBlackLance::LastUpdate(void)
{
    ActionMagicBase::LastUpdate();

    if (ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook(); pBook != nullptr && !m_bIsOver && GetState() != State::Ends)
    {
        pBook->SetPlaceOfMagic(m_pSpec->m_Head.m_Place.Get(), m_Direction, m_Direction); // 0x14056C890 (read)
    }
}

void ActionMagicBlackLance::Update(float Seconds)
{
    MoveCircle();
    ActionMagicBase::Update(Seconds);

    if (PlayableManager::GetInstance().GetBook() == nullptr)
    {
        m_bIsOver = true;

        return;
    }

    switch (GetState())
    {
    case State::Held:
        Aim(Seconds);
        PlaceLances();
        break;

    case State::LetGo:
        Aim(Seconds);
        PlaceLances();

        if (m_bFly && m_Lances.empty())
        {
            SetState(State::Shoots);
        }

        break;

    case State::Shoots:
        DropLances();
        m_Seconds -= Seconds;
        m_bIsOver = m_Seconds <= 0.0f;
        break;

    default:
        m_bIsOver = true;
        break;
    }

    m_FlyTime += m_bFly ? m_FlyRate * Seconds : 0.0f;
}

} // namespace snow
