#include "game/CPhysicalChainModelBase.h"

#include <algorithm>
#include <cmath>

#include "game/CModelMotionManager.h"
#include "game/GameRandom.h"
#include "libtp/math/VectorMath.h"
#include "libtp/mot/AimAxis.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr CVector kDown = { 0.0f, -1.0f, 0.0f }; // 0x140AE2CB0
static constexpr float kPercent = 0.01f;                // 0x140D4F030

CPhysicalChainBase::CPhysicalChainBase(const ChainRecord& Record)
    : m_Spring(Record.m_Spring),
      m_Stretch(Record.m_Stretch_maybe),
      m_PointRate(1.0f - Record.m_Lag),
      m_WindResponse(Record.m_WindResponse),
      m_Pull(Record.m_Pull),
      m_VelocityRate(Record.m_Damping * kPercent)
{
    for (size_t Axis = 0; Axis < m_Limits.size(); ++Axis)
    {
        m_Limits[Axis] = { Record.m_Limits[Axis][0], Record.m_Limits[Axis][1] };
    }
}

void CPhysicalChainBase::SetLengths(std::span<const float> Lengths, const CVector& Root)
{
    m_Links.clear();
    m_Points.assign(Lengths.size() + 1, tp::mot::CDampNo<CVector>(m_PointRate));
    m_Points[0].m_Value = Root;

    for (size_t Index = 0; Index < Lengths.size(); ++Index)
    {
        m_Links.push_back({ Lengths[Index], tp::mot::CDampNo<CVector>(m_VelocityRate) });
        m_Points[Index + 1].m_Value = m_Points[Index].m_Value + kDown * Lengths[Index];
    }

    for (tp::mot::CDampNo<CVector>& Point : m_Points)
    {
        Point.m_Goal = Point.m_Value;
    }
}

void CPhysicalChainBase::PlaceAtRest(const CVector& Root) noexcept
{
    for (int32_t Index = 0; Index <= GetLinkCount(); ++Index)
    {
        // One after the other: a chain that hangs down has its rest below the point before.
        tp::mot::CDampNo<CVector>& Point = m_Points[static_cast<size_t>(Index)];
        Point.m_Value = Index > 0 ? GetRestPosition(Index) : Root;
        Point.m_Goal = Point.m_Value;
    }
}

void CPhysicalChainBase::MoveTo(const CVector& Root) noexcept
{
    const CVector Way = Root - m_Points[0].m_Value;
    m_Points[0].m_Value = Root;
    m_Points[0].m_Goal = Root;

    for (size_t Index = 1; Index < m_Points.size(); ++Index)
    {
        m_Points[Index].m_Goal = m_Points[Index].m_Goal + Way;
        m_Points[Index].m_Value = m_Points[Index].m_Value + Way;
    }

    for (Link& Next : m_Links)
    {
        Next.m_Velocity.m_Value = {};
        Next.m_Velocity.m_Goal = {};
    }

    m_Collisions.clear();
}

void CPhysicalChainBase::AddWind(const CVector& AtStart, const CVector& AtEnd, float Unevenness) noexcept
{
    static constexpr float kForceOfWind = 0.01f;

    const int32_t Count = GetLinkCount();

    for (int32_t Index = 0; Index < Count; ++Index)
    {
        const float Place = Count > 1 ? static_cast<float>(Index) / static_cast<float>(Count - 1) : 1.0f;
        const CVector Wind = (AtEnd - AtStart) * (Place * Place) + AtStart;
        const float Strength = tp::K_MATH::GetLength(Wind);

        if (Strength <= 0.0f || m_WindResponse <= 0.0f)
        {
            continue;
        }

        const CVector Direction = tp::K_MATH::Normalize(Wind) + GameRandom::GetDirection() * Unevenness;
        const float Force = GameRandom::GetFloat(1.0f - Unevenness, Unevenness + 1.0f) * (m_WindResponse * Strength * kForceOfWind);
        CVector& Velocity = m_Links[static_cast<size_t>(Index)].m_Velocity.m_Value;

        Velocity = Direction * Force + Velocity;
    }
}

/** @brief 0x1403FCF90 (read). Retail looks at one of the six twice and leaves out the least one of the third axis; kept. */
bool CPhysicalChainBase::HasLimits(void) const noexcept
{
    static constexpr float kNoLeast = -1.0f;
    static constexpr float kNoLargest = 1.0f;

    return m_Limits[0][0] > kNoLeast || m_Limits[0][1] > kNoLeast || m_Limits[1][0] > kNoLeast || m_Limits[2][1] > kNoLeast ||
           m_Limits[1][1] < kNoLargest || m_Limits[2][1] < kNoLargest;
}

/** @brief Holds a link within the limits along the axes of the joint before it. True if that has changed its direction. */
bool CPhysicalChainBase::ApplyLimits(int32_t Index, CVector& Direction) const noexcept
{
    static constexpr size_t kAxisCount = 3;

    const CMatrix Joint = GetRestMatrix(Index - 1);
    float Allowed[kAxisCount];
    bool IsChanged = false;

    for (size_t Axis = 0; Axis < kAxisCount; ++Axis)
    {
        const float Wanted = tp::K_MATH::Dot(Joint.GetColumn(static_cast<int>(Axis)), Direction);

        Allowed[Axis] = std::min(std::max(Wanted, m_Limits[Axis][0]), m_Limits[Axis][1]);
        IsChanged = IsChanged || Allowed[Axis] != Wanted;
    }

    if (!IsChanged)
    {
        return false;
    }

    Direction = Joint.GetColumn(0) * Allowed[0] + Joint.GetColumn(1) * Allowed[1] + Joint.GetColumn(2) * Allowed[2];

    // What is missing to the whole length goes along the joint.
    if (const float Squared = tp::K_MATH::Dot(Direction, Direction); Squared < 1.0f)
    {
        Direction = Direction + Joint.GetColumn(0) * sqrtf(1.0f - Squared);
    }

    Direction = tp::K_MATH::Normalize(Direction);

    return true;
}

/** @brief A speed into a shape is turned back or shortened. */
void CPhysicalChainBase::Rebound(CVector& Velocity, const CVector& Normal) const noexcept
{
    static constexpr float kMirrors = 1.0f;       // a bounce of just that
    static constexpr float kKeptByMirror = 0.65f; // 0x140BA2E10

    if (tp::K_MATH::Dot(Velocity, Normal) >= 0.0f)
    {
        return;
    }

    if (m_Bounce != kMirrors)
    {
        Velocity = Velocity * m_Bounce;
        return;
    }

    const CVector Kept = Velocity * kKeptByMirror;
    const float Into = tp::K_MATH::Dot(Kept, Normal);

    Velocity = Normal * (Into + Into) - Kept;
}

/** @brief Out of one shape after the other. */
void CPhysicalChainBase::Collide(int32_t Index, CVector& Place) noexcept
{
    static constexpr float kGap = 0.003f; // 0x140BA2E00

    Link& Current = m_Links[static_cast<size_t>(Index) - 1];
    const CVector From = GetGoal(Index - 1);

    for (const CChainCollisionBase* pShape : m_Collisions)
    {
        CVector Normal;

        if (pShape->Test(From, Current.m_Length, Place, Normal))
        {
            Rebound(Current.m_Velocity.m_Value, Normal);
            Rebound(Current.m_Velocity.m_Goal, Normal);
            Place = Place + Normal * kGap;
        }
    }
}

void CPhysicalChainBase::Integrate(float Seconds, const CVector& Root) noexcept
{
    static constexpr float kNearRest = 0.005f; // 0x140AD78A8, of a link's length
    static constexpr float kPartOfSpring = 0.005f;

    const float Frames = Seconds * kFramesPerSecond;

    // Differs from retail on purpose: there the share is that of a frame, however short, and cloth would hang four times as stiff at 240
    // frames a second. After whole sixtieths of a second it is the same.
    const float Pull = m_Pull > 0.0f ? 1.0f - std::pow(1.0f - std::min(m_Pull, 1.0f), Frames) : 0.0f;

    m_Points[0].m_Value = Root;
    m_Points[0].m_Goal = Root;

    for (int32_t Index = 1; Index <= GetLinkCount(); ++Index)
    {
        Link& Current = m_Links[static_cast<size_t>(Index) - 1];
        CVector& Goal = m_Points[static_cast<size_t>(Index)].m_Goal;
        const CVector Rest = GetRestPosition(Index);
        const CVector& From = GetGoal(Index - 1);

        const CVector Pulled = Goal + (Rest - Goal) * Pull;
        CVector Direction = Current.m_Velocity.m_Value * Frames + Pulled - From;

        if (tp::K_MATH::HasLength(Direction))
        {
            Direction = tp::K_MATH::Normalize(Direction);

            if (HasLimits() && ApplyLimits(Index, Direction))
            {
                Current.m_Velocity.m_Value = {};
            }

            CVector Place = Direction * Current.m_Length + From;
            Collide(Index, Place);
            Goal = Place;
        }

        const CVector Back = Rest - Goal;
        const float Way = tp::K_MATH::GetLength(Back);

        if (Way > Current.m_Length * kNearRest)
        {
            Current.m_Velocity.m_Value =
                tp::K_MATH::Normalize(Back) * (Way * Way * kPartOfSpring * m_Spring * Frames) + Current.m_Velocity.m_Value;
        }
    }

    m_Collisions.clear();

    for (tp::mot::CDampNo<CVector>& Point : m_Points)
    {
        Point.Step(Frames);
    }

    for (Link& Next : m_Links)
    {
        Next.m_Velocity.Step(Frames);
    }

    if (m_PointRate < 1.0f)
    {
        KeepLengths();
    }
}

/** @brief Points that stay behind are brought back to about the length of their links. */
void CPhysicalChainBase::KeepLengths(void) noexcept
{
    for (size_t Index = 1; Index < m_Points.size(); ++Index)
    {
        const float Length = m_Links[Index - 1].m_Length;
        const CVector& From = m_Points[Index - 1].m_Value;
        CVector& Point = m_Points[Index].m_Value;

        const CVector Way = Point - From;
        const float Allowed = Length * m_Stretch;
        const float TooLong = tp::K_MATH::GetLength(Way) - Length;
        const float Kept = Length + (TooLong > Allowed ? Allowed : std::max(-Allowed, TooLong));

        Point = tp::K_MATH::Normalize(Way) * Kept + From - Point + Point;
    }
}

std::unique_ptr<CPhysicalChainModelBase> CPhysicalChainModelBase::Create(const ChainRecord& Record, CModelMotionManager& Manager)
{
    const tp::mot::Cjf* pSkeleton = Manager.GetSkeleton();
    int32_t Joint = pSkeleton != nullptr ? pSkeleton->FindBone(Record.m_FirstJoint) : tp::mot::Cjf::kNoBone;
    std::vector<int32_t> Joints;

    for (int32_t Index = 0; Index < Record.m_JointCount; ++Index)
    {
        // The root does not swing: its number stands for none here.
        if (Joint <= 0)
        {
            return nullptr;
        }

        Joints.push_back(Joint);
        Joint = pSkeleton->GetFirstChild(Joint);
    }

    if (Joints.empty())
    {
        return nullptr;
    }

    return std::unique_ptr<CPhysicalChainModelBase>(new CPhysicalChainModelBase(Record, Manager, std::move(Joints)));
}

CPhysicalChainModelBase::CPhysicalChainModelBase(const ChainRecord& Record, CModelMotionManager& Manager, std::vector<int32_t> Joints)
    : CPhysicalChainBase(Record), m_Record(Record), m_Joints(std::move(Joints)), m_Manager(Manager)
{
    std::vector<float> Lengths;

    for (const int32_t Joint : m_Joints)
    {
        Lengths.push_back(Manager.GetSkeleton()->GetLength(Joint));
    }

    // It hangs straight down, even one that rests in the motion's pose, until somebody resets it.
    SetLengths(Lengths, Manager.GetLocalMatrices().empty() ? CVector() : GetRoot());
}

CVector CPhysicalChainModelBase::GetRoot(void) const noexcept
{
    return m_Manager.GetBoneMatrix(m_Joints.front()).GetColumn(tp::K_MATH::kTranslationColumn);
}

CVector CPhysicalChainModelBase::GetRestPosition(int32_t Index) const noexcept
{
    if (m_Record.m_bRestsInPose == 0)
    {
        return Index > 0 ? kDown * GetLength(Index - 1) + GetGoal(Index - 1) : GetGoal(0);
    }

    if (Index < GetLinkCount())
    {
        return m_Manager.GetBoneMatrix(m_Joints[static_cast<size_t>(Index)]).GetColumn(tp::K_MATH::kTranslationColumn);
    }

    // The end of the last joint, which is no joint itself.
    const CMatrix Last = m_Manager.GetBoneMatrix(m_Joints[static_cast<size_t>(Index) - 1]);

    return Last.GetColumn(0) * GetLength(Index - 1) + Last.GetColumn(tp::K_MATH::kTranslationColumn);
}

CMatrix CPhysicalChainModelBase::GetRestMatrix(int32_t Index) const noexcept
{
    return m_Manager.GetBoneMatrix(m_Joints[static_cast<size_t>(std::min(Index, GetLinkCount() - 1))]);
}

void CPhysicalChainModelBase::Reset(void) noexcept
{
    PlaceAtRest(GetRoot());
    MoveTo(GetRoot());
}

void CPhysicalChainModelBase::FollowModel(void) noexcept { MoveTo(GetRestPosition(0)); }

/**
 * @brief Points the x axis at a place, and keeps the z axis as near to where it was as that allows; the sizes are gone after it.
 * 0x140402620 with 0x140402720 (read), which can do the same for the z axis.
 */
static void AimAt(CMatrix& Matrix, const CVector& Target) noexcept
{
    const CVector Way = Target - Matrix.GetColumn(tp::K_MATH::kTranslationColumn);

    if (!tp::K_MATH::HasLength(Way))
    {
        return;
    }

    const CVector X = tp::K_MATH::Normalize(Way);
    const CVector Side = tp::K_MATH::Cross(Matrix.GetColumn(2), X);
    CVector Y = tp::K_MATH::HasLength(Side) ? tp::K_MATH::Normalize(Side) : Matrix.GetColumn(1);
    CVector Z = tp::K_MATH::Cross(X, Y);

    // Turned round by more than a quarter: the other way round it is less of a turn.
    const float AlongX = tp::K_MATH::Dot(Matrix.GetColumn(0), X);
    const float AlongY = tp::K_MATH::Dot(Matrix.GetColumn(1), Y);

    if (AlongX <= 0.0f ? AlongY > 0.0f : AlongY < 0.0f)
    {
        Y = tp::K_MATH::Negate(Y);
        Z = tp::K_MATH::Negate(Z);
    }

    Matrix.SetColumn(0, X);
    Matrix.SetColumn(1, Y);
    Matrix.SetColumn(2, Z);
}

void CPhysicalChainModelBase::Update(float Seconds)
{
    static constexpr float kNoShare = 0.01f; // 0x140D4F030

    m_MotionShare.Step(Seconds * kFramesPerSecond);
    Integrate(Seconds, GetRoot());

    for (int32_t Index = 0; Index < GetLinkCount(); ++Index)
    {
        const int32_t Joint = m_Joints[static_cast<size_t>(Index)];
        const CMatrix World = m_Manager.GetBoneMatrix(Joint);
        CMatrix& Local = m_Manager.ChangeLocalMatrix(Joint);
        const CMatrix ToParent = Local * tp::K_MATH::Inverse(World);

        CMatrix Aimed = World;
        Aimed.SetColumn(tp::K_MATH::kTranslationColumn, GetPoint(Index));
        AimAt(Aimed, GetPoint(Index + 1));

        if (m_MotionShare.m_Value >= kNoShare)
        {
            Aimed = tp::mot::BlendMatrices(Aimed, World, m_MotionShare.m_Value);
        }

        Local = tp::K_MATH::RemoveScale(ToParent * Aimed);
    }
}
