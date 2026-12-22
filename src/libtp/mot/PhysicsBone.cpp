#include "libtp/mot/PhysicsBone.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "libtp/math/VectorMath.h"
#include "libtp/mot/AimAxis.h"
#include "libtp/mot/CMotionManagerBase.h"

namespace tp::mot
{

using K_MATH::CMatrix;
using K_MATH::CVector;

static constexpr int32_t kAxisCount = 3;
static constexpr float kFramesPerSecond = 60.0f;                     // 0x140D4F0B4
static constexpr float kGravity = 9.8f;                              // 0x140C8F08C, m/s^2
static constexpr float kPullOfStiffness = 3.0f;                      // 0x140D4F0A0
static constexpr float kSmallestMove = Cjf::kUnitsPerMetre * 0.001f; // 0x140ABDC10
static constexpr CVector kDown = { 0.0f, -1.0f, 0.0f };              // 0x140AE2CB0
static constexpr float kFloorFriction = 0.5f;                        // +0xC8, the same for all bones
static constexpr float kContactFade = 0.1f;                          // 0x140D4F044, for each step
static constexpr float kSmallestStretchRatio = 0.09f;                // 0x140AC4048
static constexpr float kLeastLengthShare = 0.05f;                    // 0x140ABE628

/** @brief What the parts of one step hand to each other. */
struct PhysicsBone::Step
{
    float m_Frames;
    CVector m_StartTip;
    CVector m_StartVelocity;  // before the pull
    CVector m_PulledVelocity; // after it
    float m_Friction = 1.0f;
    bool m_bHasLanded = false; // on the floor, from above
};

PhysicsBone::PhysicsBone(const PbsBone& Record, int32_t Joint, float Length) noexcept
    : m_bStretches(Record.m_StretchRatio > kSmallestStretchRatio),
      m_StretchedLength(Length),
      m_Length(Length),
      m_MinLength(std::max(Length - Length * Record.m_StretchRatio, Length * kLeastLengthShare)),
      m_MaxLength(Length * Record.m_StretchRatio + Length),
      m_StretchSpring(Record.m_StretchSpring),
      m_StretchDamping(Record.m_StretchDamping),
      m_Stiffness(Record.m_Stiffness),
      m_Damping(Record.m_Damping),
      m_Limits{ { Record.m_LimitMin2, Record.m_LimitMax2 }, { Record.m_LimitMin3, Record.m_LimitMax3 } },
      m_bHalfSphere(Record.m_bHalfSphere != 0),
      m_Bounce(Record.m_Bounce),
      m_MaxFollow(Record.m_MaxFollow),
      m_Joint(Joint),
      m_Axis(Record.m_Axis != 0 ? Record.m_Axis : 1),
      m_bHangsAlongAxis(Record.m_bHangsAlongAxis != 0),
      m_LeastMotionShare(Record.m_AnimationWeight),
      m_StretchMode(Record.m_StretchMode),
      m_StretchPower(Record.m_StretchPower)
{
}

void PhysicsBone::TakePlaceOf(const PhysicsBone& Other) noexcept
{
    m_PlaceInChain = Other.m_PlaceInChain;
    m_ChainLength = Other.m_ChainLength;
    m_WindResponse = Other.m_WindResponse;
    m_bHasFloor = Other.m_bHasFloor;
}

void PhysicsBone::Reset(const CMotionManagerBase& Manager) noexcept
{
    const CMatrix Joint = Manager.GetBoneMatrix(m_Joint);
    const CVector Origin = Joint.GetColumn(K_MATH::kTranslationColumn);

    // Retail hangs a bone that points down from where its joint was in the step before. Kept: the next step sets it right.
    m_Tip = m_bHangsAlongAxis ? K_MATH::Normalize(GetAxis(Joint, m_Axis)) * m_Length + Origin : m_RestDirection * m_Length + m_Origin;
    m_Origin = Origin;
    m_ShownTip = m_Tip;
    m_Direction = K_MATH::Normalize(m_ShownTip - m_Origin);
    m_Velocity = {};

    if (m_bStretches)
    {
        m_StretchedLength = std::clamp(K_MATH::GetLength(m_ShownTip - m_Origin), m_MinLength, m_MaxLength);
    }
}

void PhysicsBone::ResetToRest(const CMotionManagerBase& Manager) noexcept
{
    m_Origin = Manager.GetBoneMatrix(m_Joint).GetColumn(K_MATH::kTranslationColumn);
    m_Tip = m_RestDirection * m_Length + m_Origin;
    m_ShownTip = m_Tip;
    m_Direction = m_RestDirection;
    m_Force.m_Value = {};
    m_Force.m_Goal = {};
}

void PhysicsBone::CopyState(const PhysicsBone& Other) noexcept
{
    static constexpr int32_t kStepsWithoutReset = 2;

    m_Origin = Other.m_Origin;
    m_Tip = Other.m_Tip;
    m_ShownTip = Other.m_ShownTip;
    m_Direction = Other.m_Direction;
    m_Velocity = Other.m_Velocity;
    m_bStretches = Other.m_bStretches;
    m_StretchedLength = Other.m_StretchedLength;
    m_Length = Other.m_Length;
    m_MinLength = Other.m_MinLength;
    m_MaxLength = Other.m_MaxLength;
    m_StretchSpring = Other.m_StretchSpring;
    m_StretchDamping = Other.m_StretchDamping;
    m_StretchSpeed = Other.m_StretchSpeed;
    m_Force.m_Value = Other.m_Force.m_Value;
    m_Force.m_Goal = Other.m_Force.m_Goal;
    m_MotionShare = Other.m_MotionShare;
    m_HoldCount = kStepsWithoutReset;
}

void PhysicsBone::AddWind(const CVector& AtStart, const CVector& AtEnd, math::XorShift128& Random, float Unevenness) noexcept
{
    static constexpr float kSmallestUnevenness = 0.0000001f;
    static constexpr float kForceOfWind = 0.01f;

    // At its strongest at the end of the chain, and there most of all.
    const float Place =
        m_ChainLength > 1 && m_PlaceInChain >= 0 ? static_cast<float>(m_PlaceInChain) / static_cast<float>(m_ChainLength - 1) : 1.0f;
    const CVector Wind = (AtEnd - AtStart) * (Place * Place) + AtStart;
    const float Strength = K_MATH::GetLength(Wind);

    if (Strength <= 0.0f || m_WindResponse <= 0.0f)
    {
        return;
    }

    CVector Direction = K_MATH::Normalize(Wind);
    float Force = m_WindResponse * Strength * kForceOfWind;

    if (fabsf(Unevenness) >= kSmallestUnevenness)
    {
        CVector Off;
        Off.m_Z = Random.GetFloat(2.0f) - 1.0f;
        Off.m_Y = Random.GetFloat(2.0f) - 1.0f;
        Off.m_X = Random.GetFloat(2.0f) - 1.0f;

        const float Squared = K_MATH::Dot(Off, Off);
        Off = Squared > 0.0f ? Off * (1.0f / sqrtf(Squared)) : CVector{ 1.0f, 0.0f, 0.0f };

        Direction = Direction + Off * Unevenness;
        Force *= Random.GetFloat(1.0f - Unevenness, Unevenness + 1.0f);
    }

    m_Force.m_Value = Direction * Force + m_Force.m_Value;
}

bool PhysicsBone::HasLimits(void) const noexcept
{
    return m_bHalfSphere || m_Limits[0][0] > -1.0f || m_Limits[0][1] < 1.0f || m_Limits[1][0] > -1.0f || m_Limits[1][1] < 1.0f;
}

/** @brief 0x140848250 (read). */
bool PhysicsBone::Collide(const CPhysicalBoneCollision* Collision, Step& Current) noexcept
{
    bool HasHit = false;

    if (CPhysicalBoneCollision::Hit Hit; Collision != nullptr && Collision->TestPoint(m_Tip, m_Joint, Hit))
    {
        const CVector Way = Hit.m_Point - m_Tip;
        m_Tip = Hit.m_Point;

        if (K_MATH::GetLength(Way) > 0.0f)
        {
            const CVector Out = K_MATH::Normalize(Way);
            m_Velocity = m_Velocity - Out * K_MATH::Dot(m_Velocity - Current.m_StartVelocity, Out);
        }

        Current.m_Friction *= Collision->GetFriction();
        m_ContactNormal = Hit.m_Normal;
        m_ContactTime = 1.0f;
        HasHit = true;
    }

    if (!m_bHasFloor || m_FloorHeight <= m_Tip.m_Y)
    {
        return HasHit;
    }

    m_Tip.m_Y = m_FloorHeight;
    Current.m_Friction *= kFloorFriction;

    if (m_Velocity.m_Y < 0.0f)
    {
        m_Velocity.m_Y = 0.0f;
        Current.m_bHasLanded = true;
    }

    return true;
}

/** @brief The end to where the length allows it. Its speed goes on in the direction in which it has really moved. */
void PhysicsBone::Place(const CVector& Direction, const Step& Current) noexcept
{
    m_Tip = Direction * GetScaledLength() + m_Origin;
    m_Direction = Direction;

    if (Current.m_bHasLanded)
    {
        return;
    }

    const CVector Way = m_Tip - Current.m_StartTip;

    if (K_MATH::GetLength(Way) > kSmallestMove)
    {
        m_Velocity = K_MATH::Normalize(Way) * K_MATH::GetLength(m_Velocity);
    }
}

/** @brief The limits are sines along the two axes beside the bone's own, as its joint is turned by the motion. */
void PhysicsBone::ApplyLimits(const CVector& Direction, const Step& Current) noexcept
{
    const int32_t Number = std::abs(m_Axis);
    const CVector Along = GetAxis(m_JointMatrix, m_Axis);
    const CVector Beside[2] = { m_JointMatrix.GetColumn(Number % kAxisCount), m_JointMatrix.GetColumn((Number + 1) % kAxisCount) };
    float Wanted[2];
    float Allowed[2];

    for (int32_t Side = 0; Side < 2; ++Side)
    {
        Wanted[Side] = K_MATH::Dot(Beside[Side], Direction);
        Allowed[Side] = std::min(std::max(Wanted[Side], m_Limits[Side][0]), m_Limits[Side][1]);
    }

    float Rest = sqrtf(std::max(1.0f - (Allowed[1] * Allowed[1] + Allowed[0] * Allowed[0]), 0.0f));

    if (!m_bHalfSphere && K_MATH::Dot(Along, Direction) < 0.0f)
    {
        Rest = -Rest;
    }

    Place(Beside[0] * Allowed[0] + Along * Rest + Beside[1] * Allowed[1], Current);

    // What drove it against a limit is taken back, and a part of it returned. Both parts are of the speed before the contacts.
    CVector Bounce[2] = {};

    for (int32_t Side = 0; Side < 2; ++Side)
    {
        const float Speed = K_MATH::Dot(Beside[Side], Current.m_PulledVelocity);
        const bool IsDriven = (Speed < 0.0f && Allowed[Side] == m_Limits[Side][0]) || (Speed > 0.0f && Allowed[Side] == m_Limits[Side][1]);

        if (Allowed[Side] != Wanted[Side] && IsDriven)
        {
            Bounce[Side] = Beside[Side] * Speed;
        }
    }

    for (int32_t Side = 0; Side < 2; ++Side)
    {
        if (Allowed[Side] != Wanted[Side])
        {
            m_Velocity = m_Velocity - Beside[Side] * K_MATH::Dot(Beside[Side], m_Velocity) - Bounce[Side] * m_Bounce;
        }
    }
}

/** @brief 0x140848490 (read), but for a pull to a place of one's own (+0x114), which nothing in the game asks for. */
void PhysicsBone::Integrate(float Seconds, const CPhysicalBoneCollision* Collision) noexcept
{
    if (Seconds <= 0.0f)
    {
        return;
    }

    m_HoldCount = std::max(m_HoldCount - 1, 0);

    const auto GetDirection = [this](void)
    {
        const CVector Way = m_Tip - m_Origin;

        return K_MATH::GetLength(Way) > 0.0f ? K_MATH::Normalize(Way) : m_Direction;
    };

    Step Current = { Seconds * kFramesPerSecond, m_Tip, m_Velocity, {} };

    // The pull to its rest and the wind, but nothing along the string.
    static constexpr float kPull = Cjf::kUnitsPerMetre * kGravity * kPullOfStiffness;

    const CVector String = GetDirection();
    CVector Force = m_RestDirection * kPull * m_Stiffness * m_Scale + m_Force.m_Value * Current.m_Frames;
    Force = Force - String * K_MATH::Dot(String, Force);

    m_Velocity = Force * Seconds + m_Velocity;
    m_Tip = m_Velocity * Seconds + m_Tip;
    Current.m_PulledVelocity = m_Velocity;

    const bool HasSecondPass = Collision != nullptr && Collision->HasSecondPass(m_Joint);
    Collide(Collision, Current);

    if (!HasSecondPass)
    {
        m_ContactTime = 0.0f;
    }

    const CVector Direction = GetDirection();

    if (HasLimits())
    {
        const bool IsWhole = K_MATH::IsFinite(Direction) && K_MATH::IsFinite(m_JointMatrix.GetColumn(std::abs(m_Axis) % kAxisCount)) &&
                             K_MATH::IsFinite(m_JointMatrix.GetColumn((std::abs(m_Axis) + 1) % kAxisCount));

        if (!IsWhole)
        {
            return;
        }

        ApplyLimits(Direction, Current);
    }
    else
    {
        Place(Direction, Current);
    }

    if (HasSecondPass)
    {
        Current.m_bHasLanded = false;

        if (Collide(Collision, Current))
        {
            Place(GetDirection(), Current);
        }
    }

    m_Velocity = m_Velocity * powf(Current.m_Friction * m_Damping, Current.m_Frames);

    if (Current.m_Friction < 1.0f)
    {
        m_Force.m_Value = m_Force.m_Value * powf(Current.m_Friction, Current.m_Frames);
    }

    m_Force.Step(Current.m_Frames);

    if (m_bStretches)
    {
        UpdateStretch(Seconds);
    }
    else
    {
        m_ShownTip = m_Tip;
    }
}

/** @brief A spring along the string, for bones that may become longer. */
void PhysicsBone::UpdateStretch(float Seconds) noexcept
{
    // How long it is now follows from where its end was and where its origin has gone.
    if (const float Length = K_MATH::GetLength(m_ShownTip - m_Origin) / m_Scale; Length > 0.0f)
    {
        m_StretchedLength = std::clamp(Length, m_MinLength, m_MaxLength);
    }

    float Speed = -((m_StretchedLength - m_Length) * m_StretchSpring) * Seconds + m_StretchSpeed;
    m_StretchedLength += Speed;

    if (m_StretchedLength < m_MinLength)
    {
        m_StretchedLength = m_MinLength;
        Speed = fabsf(Speed);
    }
    else if (m_StretchedLength > m_MaxLength)
    {
        m_StretchedLength = m_MaxLength;
        Speed = -fabsf(Speed);
    }

    m_StretchSpeed = powf(m_StretchDamping, Seconds * kFramesPerSecond) * Speed;

    const CVector Way = m_Tip - m_Origin;
    const float Length = K_MATH::GetLength(Way);

    m_ShownTip = Length > 0.0f ? K_MATH::Normalize(Way) * (Length * m_StretchedLength / m_Length) + m_Origin : m_Tip;
}

/** @brief The string is hung up where the joint is now. A model that was put somewhere else takes the bone along. */
void PhysicsBone::FollowOrigin(const CVector& Origin, float Seconds, bool IsMoved) noexcept
{
    CVector Way = Origin - m_Origin;
    m_Origin = Origin;

    if (IsMoved)
    {
        m_Force.m_Value = {};
        m_Force.m_Goal = {};
    }
    else
    {
        const float Allowed = Seconds * kFramesPerSecond * (m_MaxFollow * m_Scale);
        const float Length = K_MATH::GetLength(Way);

        if (m_MaxFollow <= 0.0f || Seconds <= 0.0f || Length <= Allowed)
        {
            return;
        }

        Way = K_MATH::Normalize(Way) * (Length - Allowed);
    }

    m_Tip = m_Tip + Way;
    m_ShownTip = m_ShownTip + Way;
}

void PhysicsBone::Update(float Seconds, CMotionManagerBase& Manager, const CPhysicalBoneCollision* Collision, bool IsMoved)
{
    static constexpr float kSmallestScale = 0.0001f; // 0x140CE9030
    static constexpr float kMotionAlone = 0.9999f;   // 0x140B7DFF4

    if (Seconds > 0.0f && m_ContactTime > 0.0f)
    {
        m_ContactTime = std::max(m_ContactTime - kContactFade, 0.0f);
    }

    CMatrix Joint = Manager.GetBoneMatrix(m_Joint);
    const CVector JointScale = K_MATH::GetScale(Joint);

    if (JointScale.m_X < kSmallestScale || JointScale.m_Y < kSmallestScale || JointScale.m_Z < kSmallestScale)
    {
        return;
    }

    FollowOrigin(Joint.GetColumn(K_MATH::kTranslationColumn), Seconds, IsMoved);
    Joint = K_MATH::RemoveScale(Joint);

    for (int32_t Column = 0; Column <= K_MATH::kTranslationColumn; ++Column)
    {
        if (!K_MATH::IsFinite(Joint.GetColumn(Column)))
        {
            return;
        }
    }

    const float Scales[kAxisCount] = { JointScale.m_X, JointScale.m_Y, JointScale.m_Z };

    m_JointMatrix = Joint;
    m_RestDirection = m_bHangsAlongAxis ? GetAxis(Joint, m_Axis) : kDown;
    m_FloorHeight = Manager.GetRoot().GetColumn(K_MATH::kTranslationColumn).m_Y;
    m_Scale = Scales[std::abs(m_Axis) - 1];

    Integrate(Seconds, Collision);
    m_MotionShare.Step(Seconds);

    const float MotionShare = (1.0f - m_LeastMotionShare) * m_MotionShare.m_Value + m_LeastMotionShare;

    if (MotionShare < kMotionAlone)
    {
        ApplyToPose(Manager, MotionShare);
    }
}

/** @brief The columns brought to length 1, each for itself. 0x1405A1410 (read): with one of no length only the place is left. */
static CMatrix NormalizeAxes(const CMatrix& Matrix) noexcept
{
    CMatrix Result;
    Result.SetColumn(K_MATH::kTranslationColumn, Matrix.GetColumn(K_MATH::kTranslationColumn));

    for (int32_t Column = 0; Column < kAxisCount; ++Column)
    {
        if (!K_MATH::HasLength(Matrix.GetColumn(Column)))
        {
            return Result;
        }
    }

    for (int32_t Column = 0; Column < kAxisCount; ++Column)
    {
        Result.SetColumn(Column, K_MATH::Normalize(Matrix.GetColumn(Column)));
    }

    return Result;
}

/** @brief Turns the joint so that its bone points at the end of the string, and brings that back into the space of its parent. */
void PhysicsBone::ApplyToPose(CMotionManagerBase& Manager, float MotionShare) const
{
    static constexpr float kNoShare = 0.0001f;      // 0x140D4F01C
    static constexpr float kNoContact = 0.0000001f; // 0x140D4F018

    CMatrix Aimed = m_JointMatrix;

    if (m_ContactTime < kNoContact)
    {
        AimAxisAt(Aimed, m_ShownTip, m_Axis);
    }
    else
    {
        AimAxisAtWithUp(Aimed, m_ShownTip, m_ContactNormal, m_ContactTime, m_Axis);
    }

    if (MotionShare >= kNoShare)
    {
        Aimed = BlendMatrices(Aimed, m_JointMatrix, MotionShare);
    }

    CMatrix& Local = Manager.ChangeLocalMatrix(m_Joint);
    const CVector LocalScale = K_MATH::GetScale(Local);
    const CMatrix ToParent = K_MATH::RemoveScale(Local) * K_MATH::Inverse(m_JointMatrix);

    Local = K_MATH::ScaleAxes(NormalizeAxes(ToParent * Aimed), LocalScale);

    if (m_bStretches)
    {
        StretchPose(Manager, MotionShare);
    }
}

/** @brief A longer or shorter string: the child goes to its end, or the bone itself changes its size. The end of 0x14084A120 (read). */
void PhysicsBone::StretchPose(CMotionManagerBase& Manager, float MotionShare) const
{
    static constexpr float kThinnest = 0.8f;

    if (m_StretchMode == PbsBone::StretchMode_MovesChild)
    {
        const int32_t Child = Manager.GetSkeleton()->GetFirstChild(m_Joint);

        if (Child <= 0)
        {
            return;
        }

        CMatrix World = Manager.GetBoneMatrix(Child);
        CMatrix& Local = Manager.ChangeLocalMatrix(Child);
        const CMatrix ToParent = Local * K_MATH::Inverse(World);
        const CVector Place = World.GetColumn(K_MATH::kTranslationColumn);

        World.SetColumn(K_MATH::kTranslationColumn, MotionShare > 0.0f ? (Place - m_ShownTip) * MotionShare + m_ShownTip : m_ShownTip);
        Local = ToParent * World;

        return;
    }

    if (m_StretchPower <= 0.0f)
    {
        return;
    }

    const float Ratio = m_StretchedLength / m_Length;
    const float Power = powf(Ratio, m_StretchPower);
    const float Thickness = std::max(m_StretchMode == PbsBone::StretchMode_Thickens ? 2.0f - Power : Power, kThinnest);
    const int32_t Along = std::abs(m_Axis) - 1;
    CMatrix& Local = Manager.ChangeLocalMatrix(m_Joint);

    for (int32_t Column = 0; Column < kAxisCount; ++Column)
    {
        Local.SetColumn(Column, Local.GetColumn(Column) * (Column == Along ? Ratio : Thickness));
    }
}

} // namespace tp::mot
