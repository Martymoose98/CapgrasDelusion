#include "libtp/effect_lib/CEffectPartsBase.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "capgras/Log.h"
#include "libtp/effect_lib/CEffect.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/effect_lib/SimplexNoise.h"
#include "libtp/eft/ResEfd.h"

namespace tp::effect_lib
{

using eft::EmitterRecord;
using eft::ParticleRecord;

static constexpr float kFramesPerSecond = 60.0f;                                 // 0x140D4F0B4
static constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2.0f;
static constexpr float kPercent = 0.01f;                                         // 0x140D4F030
static constexpr float kSmallestInterval = 0.0001f;                              // in 0x1408CFD60
static constexpr float kLongestStretch = 10.0f;                                  // of an interval with nothing left, in 0x1408CFD60
static constexpr float kSmallestDistance = std::numeric_limits<float>::epsilon(); // between near and far, in 0x1408CFD60
static constexpr float kNoiseScale = 0.0025f;                                    // 0x140D061F0
static constexpr float kNoisePhase = 0.0001f;                                    // 0x140D4F01C
static constexpr float kNoiseForce = 100.0f;                                     // 0x140D4F0B8
static constexpr float kChildNever = 10000.0f;                                   // seconds after its life, in 0x1408D0380
static constexpr int32_t kDefaultMaxCount = 32;                                  // in 0x1407F9A30
static constexpr uint8_t kOpaque = 0xFF;

/** @brief 0x1451AF7B0 and 0x1451AF800, set in 0x14081D480 (read). */
static const CMatrix& GetQuarterTurnX(void)
{
    static const CMatrix s_Turn = MakeTurnX(kQuarterTurn);
    return s_Turn;
}

static const CMatrix& GetQuarterTurnY(void)
{
    static const CMatrix s_Turn = MakeTurnY(kQuarterTurn);
    return s_Turn;
}

/** @brief Turned by three angles in space: 4 to 7, and what is below 0. Retail compares once with and once without a sign. */
static bool TurnsInSpace(int32_t Facing) noexcept
{
    return Facing < 0 || (Facing >= ParticleRecord::Facing_SpaceAxis && Facing < ParticleRecord::Facing_Count);
}

/** @brief These have one angle on the screen. */
static bool HasScreenAngle(int32_t Facing) noexcept
{
    return !TurnsInSpace(Facing) || Facing == ParticleRecord::Facing_SpaceCamera;
}

static bool IsAnyNumber(const Vector4& Value) noexcept
{
    return Value.m_X != 0.0f || Value.m_Y != 0.0f || Value.m_Z != 0.0f;
}

static Vector4 GetAxisZ(const CMatrix& Matrix) noexcept
{
    return { Matrix.m_Rows[0][2], Matrix.m_Rows[1][2], Matrix.m_Rows[2][2], 0.0f };
}

CurvePlace CParticleStatus::GetCurvePlace(void) const noexcept
{
    return CurvePlace::Make(m_Age * m_SamplesPerSecond);
}

CEffectPartsBase::CEffectPartsBase(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File, const EmitterRecord& Emitter,
                                   const ParticleRecord& Particle, uint32_t Capacity)
    : m_Effect(Effect), m_Manager(Manager), m_File(File), m_Emitter(Emitter), m_Particle(Particle), m_Storage(Capacity)
{
    for (uint32_t Index = 0; Index < Capacity; ++Index)
    {
        m_Storage[Index].m_Next = Index + 1 < Capacity ? static_cast<int32_t>(Index + 1) : -1;
        m_Storage[Index].m_Previous = static_cast<int32_t>(Index) - 1;
    }

    m_FreeHead = 0;
    m_FreeTail = static_cast<int32_t>(Capacity) - 1;

    if (m_Emitter.m_Animation >= 0)
    {
        m_Animation = m_File.GetAnimation(m_Emitter.m_Animation);
    }
}

EffectRandom& CEffectPartsBase::GetRandom(void) const noexcept
{
    return m_Effect.GetRandom();
}

const eft::CurveRecord* CEffectPartsBase::GetCurve(int32_t Index) const noexcept
{
    return m_File.GetCurve(Index);
}

float CEffectPartsBase::EvaluateOrOne(int32_t Curve, const CurvePlace& Place) const noexcept
{
    const eft::CurveRecord* const Record = GetCurve(Curve);

    return Record != nullptr ? Evaluate(*Record, Place) : 1.0f;
}

CMatrix CEffectPartsBase::GetParticleWorld(const CParticleStatus& Particle) const noexcept
{
    return m_Particle.m_bWorld != 0 ? Particle.m_Transform : Multiply(m_World, Particle.m_Transform);
}

float CEffectPartsBase::GetCameraDistance(const CMatrix& Matrix) const noexcept
{
    return GetLength(GetTranslation(Matrix) - m_Manager.GetCameraPosition());
}

bool CEffectPartsBase::HasChildren(void) const noexcept
{
    return std::ranges::any_of(m_Particle.m_ChildEffects, [](int32_t Child) { return Child >= 0; });
}

Vector4 CEffectPartsBase::DrawAround(const Vector4& Base, const Vector4& Limit)
{
    EffectRandom& Random = GetRandom();
    Vector4 Result = Base;

    if (Limit.m_X > 0.0f)
    {
        Result.m_X += Random.DrawAround(Limit.m_X);
    }

    if (Limit.m_Y > 0.0f)
    {
        Result.m_Y += Random.DrawAround(Limit.m_Y);
    }

    if (Limit.m_Z > 0.0f)
    {
        Result.m_Z += Random.DrawAround(Limit.m_Z);
    }

    return Result;
}

Vector4 CEffectPartsBase::DrawSpread(const Vector4& Limit)
{
    EffectRandom& Random = GetRandom();
    const float Z = Random.DrawSigned();
    const float Y = Random.DrawSigned();
    const float X = Random.DrawSigned();

    return Vector4{ X, Y, Z, 0.0f } * Limit;
}

void CEffectPartsBase::Initialize(const CMatrix& Base)
{
    EffectRandom& Random = GetRandom();

    m_SelfTurning = DrawAround(ToVector(m_Emitter.m_SelfTurning), ToVector(m_Emitter.m_SelfTurningSpread)) * kFramesPerSecond;
    m_SelfSpeed = DrawAround(ToVector(m_Emitter.m_SelfSpeed), ToVector(m_Emitter.m_SelfSpeedSpread));
    m_DirectionXTurning = m_Emitter.m_DirectionXTurning;
    m_DirectionYTurning = m_Emitter.m_DirectionYTurning;

    if (m_Emitter.m_DirectionXTurningSpread > 0.0f)
    {
        m_DirectionXTurning += Random.DrawAround(m_Emitter.m_DirectionXTurningSpread);
    }

    if (m_Emitter.m_DirectionYTurningSpread > 0.0f)
    {
        m_DirectionYTurning += Random.DrawAround(m_Emitter.m_DirectionYTurningSpread);
    }

    m_World = Base;
    m_ToLocal = TransposeRotation(Base);
    m_PathAngles = ToVector(m_Emitter.m_PathRotation);
    m_NextBirth = m_Emitter.m_Interval > 0.0f ? DrawInterval(GetCameraDistance(Base)) + m_Emitter.m_Delay : -1.0f;

}

void CEffectPartsBase::Restart(const CMatrix& Base)
{
    if (m_Particle.m_bLoopsFromStart != 0)
    {
        m_PathAngles = ToVector(m_Emitter.m_PathRotation);
        m_PathTransform = MakeTurnZXY(m_PathAngles);
    }

    ++m_RestartCount;
    m_Time = 0.0f;
    m_World = Multiply(Base, m_PathTransform);

    if (m_Emitter.m_bScalesPlaces != 0)
    {
        m_World = Multiply(m_World, MakeScale(m_Effect.GetScale()));
    }

    // What lives for ever is not born a second time.
    if (m_Emitter.m_bOnce == 0 && m_Emitter.m_Life > 0.0f)
    {
        m_bFirstBirth = true;
        m_NextBirth = m_Emitter.m_Interval > 0.0f ? DrawInterval(GetCameraDistance(Base)) + m_Emitter.m_Delay : -1.0f;
    }
    else
    {
        m_Time = m_Emitter.m_Delay > 0.0f ? m_Emitter.m_Delay : 0.0f;
        m_NextBirth = -1.0f;
    }

    m_PathAngles.m_X = WrapAngle(m_PathAngles.m_X);
    m_PathAngles.m_Y = WrapAngle(m_PathAngles.m_Y);
    m_PathAngles.m_Z = WrapAngle(m_PathAngles.m_Z);

    // The rounding errors of the frames before are taken out of the matrices. 0x140827AB0 (read).
    for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
    {
        CMatrix& Transform = m_Storage[static_cast<size_t>(Index)].m_Transform;
        Transform = RemoveScale(Transform);
    }
}

void CEffectPartsBase::StopBirths(bool bNow)
{
    m_bBears = false;

    if (!HasChildren())
    {
        return;
    }

    for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
    {
        for (CEffectHandle& Child : m_Storage[static_cast<size_t>(Index)].m_Children)
        {
            if (CEffect* const Effect = m_Manager.Find(Child))
            {
                Effect->Stop(bNow);

                if (bNow)
                {
                    Child = {};
                }
            }
        }
    }
}

bool CEffectPartsBase::IsReducedByDistance(void) const noexcept
{
    return (m_Emitter.m_ReduceNear > 0.0f || m_Emitter.m_ReduceFar > 0.0f) && m_Emitter.m_Reduction > 0.0f;
}

float CEffectPartsBase::GetShareLeft(float Distance) const noexcept
{
    const float Near = m_Emitter.m_ReduceNear;
    const float Range = std::max(Near + kSmallestDistance, m_Emitter.m_ReduceFar) - Near;
    const float Passed = std::min(std::max((Distance - Near) * (1.0f / Range), 0.0f), 1.0f);

    return 1.0f - Passed * m_Emitter.m_Reduction;
}

float CEffectPartsBase::DrawInterval(float Distance)
{
    const float Around = m_Emitter.m_IntervalSpread != 0.0f ? GetRandom().DrawAround(m_Emitter.m_IntervalSpread) : 0.0f;
    const float Interval = std::max(kSmallestInterval, Around + m_Emitter.m_Interval);

    if (!IsReducedByDistance())
    {
        return Interval;
    }

    float Left = GetShareLeft(Distance);

    // Births of several are reduced by half here and by half in their number.
    if (m_Emitter.m_Count > 1 || m_Emitter.m_CountSpread > 0)
    {
        Left = sqrtf(Left);
    }

    return Interval * (Left == 0.0f ? kLongestStretch : 1.0f / Left);
}

CParticleStatus* CEffectPartsBase::Take(void)
{
    if (m_FreeHead < 0)
    {
        return nullptr;
    }

    const int32_t Taken = m_FreeHead;
    CParticleStatus& Particle = m_Storage[static_cast<size_t>(Taken)];
    m_FreeHead = Particle.m_Next;

    if (m_FreeHead >= 0)
    {
        m_Storage[static_cast<size_t>(m_FreeHead)].m_Previous = -1;
    }
    else
    {
        m_FreeTail = -1;
    }

    const bool bFirst = m_Emitter.m_bNewestFirst != 0 && IsMadeOfSprites();
    Particle.m_Next = bFirst ? m_Head : -1;
    Particle.m_Previous = bFirst ? -1 : m_Tail;

    if (Particle.m_Previous >= 0)
    {
        m_Storage[static_cast<size_t>(Particle.m_Previous)].m_Next = Taken;
    }
    else
    {
        m_Head = Taken;
    }

    if (Particle.m_Next >= 0)
    {
        m_Storage[static_cast<size_t>(Particle.m_Next)].m_Previous = Taken;
    }
    else
    {
        m_Tail = Taken;
    }

    ++m_Count;

    return &Particle;
}

void CEffectPartsBase::GiveBack(CParticleStatus& Particle)
{
    const auto Index = static_cast<int32_t>(&Particle - m_Storage.data());

    (Particle.m_Previous >= 0 ? m_Storage[static_cast<size_t>(Particle.m_Previous)].m_Next : m_Head) = Particle.m_Next;
    (Particle.m_Next >= 0 ? m_Storage[static_cast<size_t>(Particle.m_Next)].m_Previous : m_Tail) = Particle.m_Previous;

    Particle.m_Next = -1;
    Particle.m_Previous = m_FreeTail;
    (m_FreeTail >= 0 ? m_Storage[static_cast<size_t>(m_FreeTail)].m_Next : m_FreeHead) = Index;
    m_FreeTail = Index;

    --m_Count;
}

float CEffectPartsBase::GetScaleOfTime(void) const noexcept
{
    const eft::CurveRecord* const Curve = GetCurve(m_Emitter.m_TimeCurve);

    if (Curve == nullptr || m_Emitter.m_Length == 0.0f)
    {
        return 1.0f;
    }

    return Evaluate(*Curve, CurvePlace::MakeRepeating(m_Time, m_Emitter.m_Length));
}

void CEffectPartsBase::UpdatePath(float Seconds)
{
    const CurvePlace Place = CurvePlace::MakeRepeating(m_Time, m_Emitter.m_Length);
    const Vector4 Turned = ToVector(m_Emitter.m_PathTurning) * Seconds * kFramesPerSecond;
    m_PathAngles = Turned * EvaluateOrOne(m_Emitter.m_PathTurningCurve, Place) + m_PathAngles;

    // 0x1408D0830 (read).
    const auto GetOrZero = [this, &Place](int32_t Curve) -> float { return Curve >= 0 ? EvaluateOrOne(Curve, Place) : 0.0f; };

    m_PathTransform = MakeTurnZXY(m_PathAngles);
    SetTranslation(m_PathTransform, { GetOrZero(m_Emitter.m_PlaceCurves[0]), GetOrZero(m_Emitter.m_PlaceCurves[1]),
                                      GetOrZero(m_Emitter.m_PlaceCurves[2]), 1.0f });

    const Vector4 Size = { EvaluateOrOne(m_Emitter.m_PathSizeCurves[0], Place), EvaluateOrOne(m_Emitter.m_PathSizeCurves[1], Place),
                           EvaluateOrOne(m_Emitter.m_PathSizeCurves[2], Place), 1.0f };
    m_PathTransform = Multiply(m_PathTransform, MakeScale(Size));
}

void CEffectPartsBase::UpdatePlace(float Seconds, const CMatrix& Base)
{
    const Vector4& Scale = m_Effect.GetScale();
    m_LastWorld = m_World;

    CMatrix Local;

    if (IsNotZero(m_SelfTurning))
    {
        Local = MakeTurnZXYByProduct(m_SelfTurning * m_Time);
    }

    if (IsNotZero(m_SelfSpeed))
    {
        SetTranslation(Local, (m_SelfSpeed * Scale) * m_Time);
    }

    if (m_Emitter.m_Animation >= 0)
    {
        CMatrix Moved;
        m_bIsHidden = !m_Animation.GetMatrix(fmodf(m_Time * kFramesPerSecond, m_Animation.GetLength()), Moved);
        SetTranslation(Moved, GetTranslation(Moved) * (Scale * ToVector(m_Emitter.m_AnimationScale)));
        Local = Multiply(Local, Moved);
    }

    if (m_Emitter.m_Path != EmitterRecord::Path_None)
    {
        UpdatePath(Seconds);
        Local = Multiply(Local, m_PathTransform);
    }

    if (m_Emitter.m_bScalesPlaces != 0)
    {
        Local = Multiply(Local, MakeScale(Scale));
    }

    m_Local = Local;
    m_World = Multiply(Base, Local);

    if (m_Emitter.m_Wind > 0.0f || m_Emitter.m_CurvedSpeedCurve >= 0)
    {
        m_ToLocal = RemoveScale(TransposeRotation(m_World));
    }
}

bool CEffectPartsBase::Update(float Seconds, const CMatrix& Base, bool bOnlyPlace)
{
    const float Passed = Seconds * GetScaleOfTime();
    UpdatePlace(Passed, Base);

    if (bOnlyPlace)
    {
        return true;
    }

    const bool bStarted = m_Time >= m_Emitter.m_Delay;

    if (m_bFirstBirth && bStarted)
    {
        // The way of the emitter counts twice here (0x1408D1060, read).
        Bear(Multiply(m_World, m_PathTransform), 0.0f);
        m_bFirstBirth = false;
    }

    if (bStarted)
    {
        const bool bStripe = m_Particle.m_Kind == ParticleRecord::Kind_Trace || m_Particle.m_Kind == ParticleRecord::Kind_Trace5;
        const bool bMoves = m_Emitter.m_Path != EmitterRecord::Path_Rigid || bStripe;
        int32_t Next = m_Head;

        while (Next >= 0)
        {
            CParticleStatus& Particle = m_Storage[static_cast<size_t>(Next)];
            Next = Particle.m_Next;
            Particle.m_Age += Passed;

            if (bMoves)
            {
                UpdateParticle(Particle, Passed);
            }

            if (AgeParticle(Particle))
            {
                for (CEffectHandle& Child : Particle.m_Children)
                {
                    if (CEffect* const Effect = m_Manager.Find(Child))
                    {
                        Effect->Stop(false);
                    }

                    Child = {};
                }

                GiveBack(Particle);
            }
        }
    }

    m_Time += Passed;

    if (m_Emitter.m_Length > 0.0f && m_Time >= m_Emitter.m_Length + m_Emitter.m_Delay)
    {
        return false;
    }

    UpdateBirths(Base);

    return true;
}

bool CEffectPartsBase::AgeParticle(CParticleStatus& Particle)
{
    // Those along the way of the effect are gone after one frame, whatever their age.
    if (Particle.m_Age < Particle.m_Life && m_Particle.m_bAlongWay == 0)
    {
        return false;
    }

    if (m_Emitter.m_Life > 0.0f)
    {
        return true;
    }

    // It begins again.
    Particle.m_Age -= Particle.m_Life;

    if (Particle.m_Age >= Particle.m_Life)
    {
        Particle.m_Age = 0.0f;
    }

    if (m_Particle.m_bLoopsFromStart != 0)
    {
        Particle.m_Transform = Particle.m_BirthTransform;
        Particle.m_Angles = Particle.m_Turning;
        UpdateParticle(Particle, Particle.m_Age);
    }

    return false;
}

void CEffectPartsBase::UpdateBirths(const CMatrix& Base)
{
    if (m_Particle.m_bAlongWay != 0)
    {
        BearAlongWay();
        return;
    }

    if (m_NextBirth <= 0.0f || m_Time < m_NextBirth || !m_bBears)
    {
        return;
    }

    const float Distance = GetCameraDistance(Base);

    if (m_Emitter.m_bSpreadBirths != 0)
    {
        BearOnTheWay(Distance);
        m_NextBirth = DrawInterval(Distance) + m_Time;
        return;
    }

    m_NextBirth = DrawInterval(Distance) + m_Time;
    Bear(m_World, 0.0f);
}

/** @brief Between two transforms, number by number. 0x1408217C0 (read). */
static CMatrix Mix(const CMatrix& From, const CMatrix& To, float Share) noexcept
{
    CMatrix Result;

    for (size_t Row = 0; Row + 1 < std::size(Result.m_Rows); ++Row)
    {
        for (size_t Column = 0; Column < std::size(Result.m_Rows[Row]); ++Column)
        {
            Result.m_Rows[Row][Column] = (To.m_Rows[Row][Column] - From.m_Rows[Row][Column]) * Share + From.m_Rows[Row][Column];
        }
    }

    return Result;
}

void CEffectPartsBase::BearAlongWay(void)
{
    static constexpr int32_t kSpans = 32; // in the whole way; the last two are never reached

    const int32_t Count = std::max(m_Particle.m_AlongWayCount, 1);
    const float Step = m_Particle.m_AlongWayLength / static_cast<float>(Count);
    const auto GetPoint = [this](int32_t Number) { return m_Effect.GetLastPlace(static_cast<uint32_t>(std::max(Number, 0))); };
    float Along = m_Particle.m_AlongWayLength - Step;

    // From the farthest one, which is the oldest too, to the effect itself.
    for (int32_t Number = Count - 1; Number >= 0; --Number)
    {
        const int32_t Span = std::min(static_cast<int32_t>(Along * static_cast<float>(kSpans)), kSpans - 2);
        const float T = (Along - static_cast<float>(Span) / static_cast<float>(kSpans)) * static_cast<float>(kSpans);
        const float T2 = T * T;
        const float T3 = T2 * T;

        const Vector4 Place = GetPoint(Span) * (T3 * 1.5f - T2 * 2.5f + 1.0f) + GetPoint(Span - 1) * (T2 - (T3 + T) * 0.5f) +
                              GetPoint(Span + 1) * (T2 + T2 - T3 * 1.5f + T * 0.5f) + GetPoint(Span + 2) * ((T3 - T2) * 0.5f);

        CMatrix World = m_World;
        SetTranslation(World, Place);
        Bear(World, std::max(static_cast<float>(Number) * m_Emitter.m_Life / static_cast<float>(Count), 0.0f));
        Along -= Step;
    }
}

void CEffectPartsBase::BearOnTheWay(float Distance)
{
    static constexpr int32_t kMostBirths = 16;

    const float Late = m_Time - m_NextBirth;
    const float Left = GetShareLeft(Distance);
    const float Stretch = Left == 0.0f ? kLongestStretch : 1.0f / Left;
    const int32_t Count = std::min(static_cast<int32_t>(Late / (Stretch * m_Emitter.m_Interval)) + 1, kMostBirths);

    if (Count <= 1)
    {
        Bear(m_World, 0.0f);
        return;
    }

    for (int32_t Number = 0; Number < Count; ++Number)
    {
        const float Share = static_cast<float>(Number) / static_cast<float>(Count - 1);
        Bear(Mix(m_LastWorld, m_World, Share), Share * Late);
    }
}

void CEffectPartsBase::BearAtNodes(const CMatrix& World, float Age)
{
    const Vector4 Scale = ToVector(m_Emitter.m_AnimationScale);
    const Vector4 Shift = m_Emitter.m_bScalesPlaces != 0 ? Scale : Scale * m_Effect.GetScale();
    const uint32_t NodeCount = m_File.GetAnimationNodeCount(m_Emitter.m_BirthAnimation);

    // Retail does not look whether a node is hidden, and then has the place of the one before it.
    CMatrix Node;

    for (uint32_t Number = 0; Number < NodeCount; ++Number)
    {
        CParticleStatus* const Particle = Create(World, static_cast<int32_t>(Number), Age);

        if (Particle == nullptr)
        {
            continue;
        }

        ++m_BirthCount;
        CMatrix Moved;

        if (m_File.GetAnimation(m_Emitter.m_BirthAnimation, Number).GetMatrix(0.0f, Moved))
        {
            Node = Moved;
        }

        Moved = Node;
        SetTranslation(Moved, GetTranslation(Moved) * Shift);
        Particle->m_Transform = Multiply(Particle->m_Transform, Moved);
        Particle->m_Speed = TransformDirection(Moved, Particle->m_Speed);
    }
}

void CEffectPartsBase::Bear(const CMatrix& World, float Age)
{
    if (m_Emitter.m_BirthAnimation >= 0)
    {
        BearAtNodes(World, Age);
        return;
    }

    int32_t Count = m_Emitter.m_Count;

    if (m_Emitter.m_CountSpread != 0)
    {
        const int32_t Spread = m_Emitter.m_CountSpread;
        Count = Count - Spread + static_cast<int32_t>(GetRandom().Draw()) % (2 * Spread + 1);
    }

    if (Count > 1 && IsReducedByDistance())
    {
        Count = static_cast<int32_t>(ceilf(sqrtf(GetShareLeft(GetCameraDistance(World))) * static_cast<float>(Count)));
    }

    const float Length = m_Emitter.m_Length > 0.0f ? m_Emitter.m_Length : m_Effect.GetRecord().m_Length;

    if (const eft::CurveRecord* const Curve = GetCurve(m_Emitter.m_CountCurve); Curve != nullptr && Length > 0.0f)
    {
        const CurvePlace Place = CurvePlace::Make(m_Time / Length * CurvePlace::kLastSample);
        Count = static_cast<int32_t>(static_cast<float>(Count) * Evaluate(*Curve, Place));
    }

    for (int32_t Number = 0; Number < Count; ++Number)
    {
        if (CParticleStatus* const Particle = Create(World, Number, Age))
        {
            ++m_BirthCount;
            UpdateParticle(*Particle, 0.0f);
        }
    }
}

CParticleStatus* CEffectPartsBase::Create(const CMatrix& World, int32_t Number, float Age)
{
    // The others do not keep to the number of the record: there are as many as retail's class has room for.
    const int32_t MaxCount = m_Emitter.m_MaxCount > 0 ? m_Emitter.m_MaxCount : kDefaultMaxCount;

    if (m_Count == m_Storage.size() || (IsMadeOfSprites() && static_cast<int32_t>(m_Count) >= MaxCount))
    {
        return nullptr;
    }

    // 0x1407FCAD0 (read): one without a mesh is not born, so it draws no random numbers and starts no effects.
    if (m_Particle.m_Kind == ParticleRecord::Kind_Model && m_Particle.m_MeshName[0] == '\0')
    {
        return nullptr;
    }

    CParticleStatus* const Particle = Take();

    if (Particle != nullptr)
    {
        InitializeParticle(*Particle, World, Number, Age);
        OnBorn(*Particle);
        m_bHasMoved = false;
    }

    return Particle;
}

Vector4 CEffectPartsBase::DrawPlace(void)
{
    EffectRandom& Random = GetRandom();
    const eft::Float4& Limits = m_Emitter.m_VolumeAngles;
    const float AngleX = Limits.m_X != Limits.m_Y ? Random.DrawBetween(Limits.m_X, Limits.m_Y) : Limits.m_X;
    const float AngleY = Limits.m_Z != Limits.m_W ? Random.DrawBetween(Limits.m_Z, Limits.m_W) : Limits.m_Z;
    const Vector4 Direction = GetAxisZ(MakeTurnZXYByProduct({ AngleX, AngleY, 0.0f, 0.0f }));

    const float Inner = m_Emitter.m_InnerRadius;
    const float Outer = m_Emitter.m_OuterRadius;
    const float Radius = Inner != Outer ? Random.DrawBetween(Inner, Outer) : Inner;

    return Direction * Radius * ToVector(m_Emitter.m_Extent);
}

void CEffectPartsBase::InitializeParticle(CParticleStatus& Particle, const CMatrix& World, int32_t Number, float Age)
{
    Particle.m_Children.fill({});
    Particle.m_Flags &= CParticleStatus::Flag_KeptAtBirth;
    Particle.m_Random = static_cast<uint16_t>(GetRandom().Draw());
    Particle.m_Push = {};
    Particle.m_MovedTime = 0.0f;
    std::fill(std::begin(Particle.m_ScreenAngles), std::end(Particle.m_ScreenAngles), 0.0f);

    const auto InRow = static_cast<float>(Number);
    CMatrix Direction;
    const Vector4 Rotation = InitializeSpeedAndRotation(Particle, Direction, InRow);
    const int32_t Facing = m_Particle.m_Facing;

    if (TurnsInSpace(Facing) || Facing == ParticleRecord::Facing_CameraLit)
    {
        if (m_Emitter.m_bLooksAlongSpeed == 0)
        {
            Particle.m_Transform = MakeTurnZXY(Rotation);
        }
        else if (IsAnyNumber(Particle.m_Speed))
        {
            const CMatrix Along = Multiply(LookAlong(Normalize(Particle.m_Speed)), GetQuarterTurnY());
            Particle.m_Transform = Multiply(Along, MakeTurnZXY(Rotation));
        }

        if (const auto QuarterTurn = static_cast<int32_t>(Rotation.m_W); QuarterTurn != 0)
        {
            Particle.m_Transform = Multiply(Particle.m_Transform, QuarterTurn == 1 ? GetQuarterTurnX() : GetQuarterTurnY());
        }
    }
    else
    {
        Particle.m_Transform = CMatrix();
    }

    if (HasScreenAngle(Facing))
    {
        std::fill(std::begin(Particle.m_ScreenAngles), std::end(Particle.m_ScreenAngles), Rotation.m_Z);
    }

    InitializePlace(Particle, Direction, InRow);

    if (m_Emitter.m_bBirthFrame != 0)
    {
        ApplyBirthFrame(Particle);
    }

    if (m_Particle.m_bWorld != 0)
    {
        Particle.m_Transform = Multiply(World, Particle.m_Transform);
        Particle.m_Speed = TransformDirection(World, Particle.m_Speed);
    }

    InitializeTurning(Particle);
    InitializeLife(Particle, Age);
    InitializeLook(Particle);

    for (uint32_t Child = 0; Child < ParticleRecord::kChildCount; ++Child)
    {
        Particle.m_ChildTimers[Child] = m_Particle.m_ChildEffects[Child] >= 0 ? m_Particle.m_ChildDelays[Child] : -1.0f;
    }

    Particle.m_Opacities.fill(kOpaque);
    Particle.m_Speed = ToVector(m_Emitter.m_AddedSpeed) + Particle.m_Speed;
    Particle.m_BirthTransform = Particle.m_Transform;
    Particle.m_Turning = Particle.m_Angles;

    if (Age > 0.0f)
    {
        TurnByAge(Particle, Age);
    }
}

Vector4 CEffectPartsBase::InitializeSpeedAndRotation(CParticleStatus& Particle, CMatrix& Direction, float Number)
{
    EffectRandom& Random = GetRandom();
    float Speed = m_Emitter.m_Speed;

    if (m_Emitter.m_SpeedSpread > 0.0f)
    {
        Speed += Random.DrawAround(m_Emitter.m_SpeedSpread);
    }

    const float AroundX = m_Emitter.m_DirectionXSpread != 0.0f ? Random.DrawAround(m_Emitter.m_DirectionXSpread) : 0.0f;
    const float AroundY = m_Emitter.m_DirectionYSpread != 0.0f ? Random.DrawAround(m_Emitter.m_DirectionYSpread) : 0.0f;
    const float AngleX = m_Time * m_DirectionXTurning + (AroundX + m_Emitter.m_DirectionX);
    const float AngleY = m_Time * m_DirectionYTurning + (AroundY + m_Emitter.m_DirectionY);

    if (AngleX != 0.0f || AngleY != 0.0f)
    {
        Direction = MakeTurnXY(WrapAngle(AngleX), WrapAngle(AngleY));
    }

    Particle.m_Speed = TransformPoint(Direction, { 0.0f, 0.0f, Speed, 0.0f });
    Vector4 Rotation = ToVector(m_Emitter.m_Rotation);

    if (m_Emitter.m_Shape != EmitterRecord::Shape_Volume)
    {
        Rotation = ToVector(m_Emitter.m_RowRotation) * Number + Rotation;
        Particle.m_Speed = TransformPoint(MakeTurnZXYByProduct(Rotation), Particle.m_Speed);
    }

    return Rotation + DrawSpread(ToVector(m_Emitter.m_RotationSpread));
}

void CEffectPartsBase::InitializePlace(CParticleStatus& Particle, const CMatrix& Direction, float Number)
{
    const Vector4 Middle = ToVector(m_Emitter.m_Middle);
    Vector4 Place = Middle;

    if (m_Emitter.m_Path == EmitterRecord::Path_MovesBirth)
    {
        Place = TransformPoint(m_PathTransform, Place);
        Particle.m_Speed = TransformPoint(m_PathTransform, Particle.m_Speed);
    }

    if (m_Emitter.m_Shape == EmitterRecord::Shape_Volume)
    {
        if (m_Emitter.m_OuterRadius > 0.0f)
        {
            Place = Place + DrawPlace();
        }
    }
    else
    {
        const eft::Float4& Step = m_Emitter.m_Extent;
        Place = Place + Vector4{ Step.m_X, Step.m_Y, Step.m_Z, 0.0f } * Number;

        if (m_Emitter.m_bRowTurns != 0)
        {
            Place = TransformPoint(MakeTurnZXY(ToVector(m_Emitter.m_RowAngles) * Number), Place);
        }
    }

    const Vector4 Scaled = Place * m_Effect.GetScale();
    SetTranslation(Particle.m_Transform, Scaled);

    if (m_Emitter.m_Aim == EmitterRecord::Aim_None)
    {
        return;
    }

    Vector4 ToMiddle = (Middle - Place) + ToVector(m_Emitter.m_AimOffset);

    if (m_Emitter.m_Aim == EmitterRecord::Aim_MiddleLevel || m_Emitter.m_Aim == EmitterRecord::Aim_AwayLevel)
    {
        ToMiddle.m_Y = 0.0f;
    }

    if (!IsAnyNumber(ToMiddle))
    {
        return;
    }

    const Vector4 Aimed = GetAxisZ(Multiply(LookAlong(Normalize(ToMiddle)), Direction));
    const bool bTowards = m_Emitter.m_Aim == EmitterRecord::Aim_Middle || m_Emitter.m_Aim == EmitterRecord::Aim_MiddleLevel;
    const float Speed = GetLength(Particle.m_Speed);

    Particle.m_Speed = Aimed * (bTowards ? Speed : -Speed);
    Particle.m_Transform = Multiply(Multiply(LookAlong(Aimed), GetQuarterTurnY()), Particle.m_Transform);
    SetTranslation(Particle.m_Transform, Scaled);
}

void CEffectPartsBase::ApplyBirthFrame(CParticleStatus& Particle)
{
    const auto Births = static_cast<float>(m_BirthCount);

    const Vector4 Turned = DrawAround(ToVector(m_Emitter.m_FrameRotation), ToVector(m_Emitter.m_FrameRotationSpread)) +
                           ToVector(m_Emitter.m_FrameRotationStep) * Births;
    const Vector4 Place = (ToVector(m_Emitter.m_FramePlaceStep) * Births +
                           DrawAround(ToVector(m_Emitter.m_FramePlace), ToVector(m_Emitter.m_FramePlaceSpread))) *
                          m_Effect.GetScale();
    const Vector4 PlaceTurned = DrawAround(ToVector(m_Emitter.m_PlaceRotation), ToVector(m_Emitter.m_PlaceRotationSpread)) +
                                ToVector(m_Emitter.m_PlaceRotationStep) * Births;

    CMatrix Frame = MakeTurnZXYByProduct(m_Emitter.m_bFrameTurnsBoth != 0 ? PlaceTurned + Turned : Turned);
    SetTranslation(Frame, TransformPoint(MakeTurnZXYByProduct(PlaceTurned), Place));

    Particle.m_Transform = Multiply(Frame, Particle.m_Transform);
    Particle.m_Speed = TransformDirection(Frame, Particle.m_Speed);
}

void CEffectPartsBase::InitializeTurning(CParticleStatus& Particle)
{
    if (TurnsInSpace(m_Particle.m_Facing))
    {
        Particle.m_Angles = ToVector(m_Emitter.m_Turning) + DrawSpread(ToVector(m_Emitter.m_TurningSpread));
        return;
    }

    const float Spread = m_Emitter.m_TurningSpread.m_Z;
    Particle.m_Angles.m_Z = (Spread != 0.0f ? GetRandom().DrawAround(Spread) : 0.0f) + m_Emitter.m_Turning.m_Z;
}

void CEffectPartsBase::InitializeLife(CParticleStatus& Particle, float Age)
{
    Particle.m_Life = fabsf(m_Emitter.m_Life);

    if (m_Emitter.m_LifeSpread > 0.0f)
    {
        Particle.m_Life += GetRandom().DrawAround(m_Emitter.m_LifeSpread);
    }

    if (m_Emitter.m_Life == 0.0f && m_Emitter.m_LifeSpread == 0.0f)
    {
        Particle.m_Life = m_Effect.GetRecord().m_Length;
    }

    Particle.m_SamplesPerSecond = Particle.m_Life > 0.0f ? CurvePlace::kLastSample / Particle.m_Life : 0.0f;
    Particle.m_Age = Age > Particle.m_Life ? Particle.m_Life : Age;
}

void CEffectPartsBase::InitializeLook(CParticleStatus& Particle)
{
    EffectRandom& Random = GetRandom();

    if (m_Particle.m_Kind == ParticleRecord::Kind_Model)
    {
        const auto DrawOrZero = [&Random](float Limit) -> float { return Limit != 0.0f ? Random.DrawAround(Limit) : 0.0f; };
        const float Common = DrawOrZero(m_Particle.m_SizeSpread) + 1.0f;
        const float X = DrawOrZero(m_Particle.m_SizeSpreads[0]);
        const float Y = DrawOrZero(m_Particle.m_SizeSpreads[1]);
        const float Z = DrawOrZero(m_Particle.m_SizeSpreads[2]);

        // The first is drawn before the common one is made 1 larger, which changes nothing.
        Particle.m_Size[0] = (Common + X) * m_Particle.m_Size[0];
        Particle.m_Size[1] = (Common + Y) * m_Particle.m_Size[1];
        Particle.m_Size[2] = (Common + Z) * m_Particle.m_Size[2];

        return;
    }

    const auto DrawShare = [&Random](float Percent) -> float
    { return 1.0f - (Percent != 0.0f ? Random.DrawAround(Percent * kPercent) : 0.0f); };
    const float Common = DrawShare(m_Emitter.m_SizeSpread);
    const float Width = DrawShare(m_Emitter.m_WidthSpread);
    const float Height = DrawShare(m_Emitter.m_HeightSpread);

    Particle.m_Size[0] = Width * Common * m_Emitter.m_Width;
    Particle.m_Size[1] = Height * Common * m_Emitter.m_Height;

    int32_t TextureCount = 0;

    while (TextureCount < static_cast<int32_t>(EmitterRecord::kTextureCount) && m_Emitter.m_Textures[TextureCount] >= 0)
    {
        ++TextureCount;
    }

    if (TextureCount > 0)
    {
        const auto PerSet = static_cast<int32_t>(GetTexturesPerSet(m_Particle.m_Shader));
        const int32_t SetCount = (TextureCount - 1) / PerSet + 1;
        Particle.m_FirstTexture = TextureCount > PerSet ? static_cast<int32_t>(Random.Draw()) % SetCount * PerSet : 0;
    }

    const auto DrawFlip = [&Random](int32_t Flip) -> bool { return Flip == 1 ? (Random.Draw() & 1) == 0 : Flip != 0; };
    const auto SetFlag = [&Particle](CParticleStatus::Flag Flag, bool bSet)
    { Particle.m_Flags = static_cast<uint8_t>(bSet ? Particle.m_Flags | Flag : Particle.m_Flags & ~Flag); };

    SetFlag(CParticleStatus::Flag_FlippedU, DrawFlip(m_Particle.m_FlipU));
    SetFlag(CParticleStatus::Flag_FlippedV, DrawFlip(m_Particle.m_FlipV));
}

void CEffectPartsBase::TurnByAge(CParticleStatus& Particle, float Age)
{
    const CurvePlace Place = Particle.GetCurvePlace();
    const float Frames = Age * kFramesPerSecond;

    if (TurnsInSpace(m_Particle.m_Facing))
    {
        if (m_Emitter.m_bTurns != 0)
        {
            const Vector4 Turned = Particle.m_Angles * Frames * EvaluateOrOne(m_Particle.m_TurningCurve, Place);
            Particle.m_Transform = Multiply(Particle.m_Transform, MakeTurnZXY(Turned));
        }

        return;
    }

    if (Particle.m_Angles.m_Z == 0.0f)
    {
        return;
    }

    const float Turned = Frames * (Particle.m_Angles.m_Z * EvaluateOrOne(m_Particle.m_TurningCurve, Place));

    for (float& Angle : Particle.m_ScreenAngles)
    {
        Angle = WrapAngle(Turned + Angle);
    }
}

Vector4 CEffectPartsBase::ApplySpeedCurves(Vector4 Speed, const CurvePlace& Place) const noexcept
{
    const int32_t* const Curves = m_Particle.m_SpeedCurves;

    if (Curves[0] <= ParticleRecord::kNoSpeedCurves)
    {
        return Speed;
    }

    if (m_Particle.m_bOneSpeedCurve != 0)
    {
        return Speed * EvaluateOrOne(Curves[0], Place);
    }

    Speed.m_X *= EvaluateOrOne(Curves[0], Place);
    Speed.m_Y *= EvaluateOrOne(Curves[1], Place);
    Speed.m_Z *= EvaluateOrOne(Curves[2], Place);

    return Speed;
}

Vector4 CEffectPartsBase::GetSpeed(CParticleStatus& Particle, const CurvePlace& Place, float Seconds)
{
    const Vector4 Acceleration = ToVector(m_Emitter.m_Acceleration);

    if ((Particle.m_Flags & CParticleStatus::Flag_KeepsSpeed) != 0)
    {
        Particle.m_Speed = Acceleration * Seconds + Particle.m_Speed;
        return Particle.m_Speed;
    }

    Vector4 Speed = ApplySpeedCurves(Particle.m_Speed, Place);
    Speed = Speed + Acceleration * Particle.m_Age;

    if (m_Emitter.m_CurvedSpeedCurve >= 0)
    {
        const Vector4 Added = ToVector(m_Emitter.m_CurvedSpeed) * EvaluateOrOne(m_Emitter.m_CurvedSpeedCurve, Place);
        Speed = Speed + (m_Particle.m_bWorld != 0 ? Added : TransformPoint(m_ToLocal, Added));
    }

    return Speed;
}

void CEffectPartsBase::TurnParticle(CParticleStatus& Particle, const CurvePlace& Place, const Vector4& Speed, float Seconds)
{
    const float Frames = Seconds * kFramesPerSecond;

    if (!TurnsInSpace(m_Particle.m_Facing))
    {
        const float Turning = Particle.m_Angles.m_Z * EvaluateOrOne(m_Particle.m_TurningCurve, Place);

        if (Turning != 0.0f)
        {
            for (float& Angle : Particle.m_ScreenAngles)
            {
                Angle = WrapAngle(Frames * Turning + Angle);
            }
        }

        return;
    }

    if (m_Particle.m_Facing == ParticleRecord::Facing_AlongSpeed || m_Particle.m_Facing == ParticleRecord::Facing_AlongSpeedUp)
    {
        if (!IsNotZero(Speed))
        {
            return;
        }

        CMatrix Along;

        if (m_Particle.m_Facing == ParticleRecord::Facing_AlongSpeed)
        {
            Along = LookAlong(Speed, { 0.0f, 1.0f, 0.0f, 0.0f });
        }
        else
        {
            const Vector4 Up = Normalize(Speed);
            const Vector4 Side = Cross(Up, { 0.0f, 0.0f, 1.0f, 0.0f });
            Along = LookAlong(Cross(IsNotZero(Side) ? Normalize(Side) : Vector4{ 0.0f, 1.0f, 0.0f, 0.0f }, Up), Up);
        }

        Particle.m_Transform = Multiply(Along, Particle.m_BirthTransform);
        return;
    }

    if (m_Emitter.m_bTurns != 0)
    {
        const Vector4 Turned = Particle.m_Turning * Frames * EvaluateOrOne(m_Particle.m_TurningCurve, Place);
        Particle.m_Angles = Vector4{ Turned.m_X, Turned.m_Y, Turned.m_Z, 0.0f } + Particle.m_Angles;
        Particle.m_Transform = Multiply(Particle.m_BirthTransform, MakeTurnZXY(Particle.m_Angles));
    }
}

/**
 * @brief How much a push is kept, and how often a force is added to it, in so many sixtieths of a second.
 *
 * Differs from retail on purpose: there the wind and the turbulence push once a frame, however long that is. Its frames are a sixtieth of a
 * second or longer; with 240 of ours in a second everything would be blown four times as hard. A whole sixtieth gives what retail has.
 */
struct PushShare
{
    float m_Kept;
    float m_Times;

    PushShare(float KeptPerFrame, float Seconds) noexcept
    {
        static constexpr float kNearlyAll = 0.9999f;

        const float Frames = Seconds * kFramesPerSecond;
        m_Kept = KeptPerFrame > 0.0f ? std::pow(KeptPerFrame, Frames) : 0.0f;
        m_Times = KeptPerFrame > 0.0f && KeptPerFrame < kNearlyAll ? (1.0f - m_Kept) / (1.0f - KeptPerFrame) : KeptPerFrame > 0.0f ? Frames : 1.0f;
    }
};

void CEffectPartsBase::BlowParticle(CParticleStatus& Particle, const CurvePlace& Place, Vector4& Speed, float Seconds) const
{
    static constexpr float kLeastShare = 0.4f; // some particles are lighter than others
    static constexpr float kShareSpread = 0.8f;
    static constexpr float kLeastPace = 0.003f; // how much of the difference is made up for in a frame
    static constexpr float kPaceSpread = 0.017f;

    const Vector4& Wind = m_Manager.GetWind();

    if (m_Emitter.m_Wind <= 0.0f || !IsNotZero(Wind))
    {
        return;
    }

    const float Lightness = static_cast<float>(Particle.m_Random) * EffectRandom::kPerNumber;
    const float Strength = m_Emitter.m_Wind * EvaluateOrOne(m_Emitter.m_WindCurve, Place);
    const Vector4 Blown = Wind * ((Lightness * kShareSpread + kLeastShare) * Strength);
    const Vector4 Aim = m_Particle.m_bWorld != 0 ? Blown : TransformPoint(m_ToLocal, Blown);

    const PushShare Share(1.0f - (Lightness * kPaceSpread + kLeastPace), Seconds);
    Particle.m_Push = Particle.m_Push + (Aim - Particle.m_Push) * (1.0f - Share.m_Kept);
    Speed = Speed + Particle.m_Push;
}

Vector4 CEffectPartsBase::GetPull(const Vector4& Position) const noexcept
{
    static constexpr float kLeastWay = 1e-5f;

    const float Range = m_Emitter.m_PullOuterRadius - m_Emitter.m_PullInnerRadius;
    const Vector4 Way = GetTranslation(m_World) + ToVector(m_Emitter.m_PullPlace) - Position;
    const float Distance = GetLength(Way);

    if (Range <= kLeastWay || Distance < kLeastWay)
    {
        return {};
    }

    const float Outside = std::max(Distance - m_Emitter.m_PullInnerRadius, 0.0f);
    const float Part = m_Emitter.m_PullStrength >= 0.0f ? std::min(Range, Outside) : std::max(Range - Outside, 0.0f);

    return Normalize(Way) * (Part * (m_Emitter.m_PullStrength / Range));
}

void CEffectPartsBase::PushParticle(CParticleStatus& Particle, const CurvePlace& Place, const Vector4& Position, Vector4& Speed, float Seconds)
{
    BlowParticle(Particle, Place, Speed, Seconds);

    if (m_Emitter.m_bTurbulence == 0)
    {
        return;
    }

    const float Strength = m_Emitter.m_TurbulenceStrength * EvaluateOrOne(m_Particle.m_TurbulenceCurve, Place);
    const float Time = m_Emitter.m_TurbulenceSpeed * m_Effect.GetRealTime() + static_cast<float>(m_Effect.GetNoisePhase()) * kNoisePhase;
    const Vector4 Noise = GetTurbulence(Position, Time, m_Emitter.m_TurbulenceScale * kNoiseScale);

    Vector4 Force = Noise * (Strength * kNoiseForce);

    if (m_Emitter.m_PullOuterRadius != 0.0f)
    {
        Force = Force + GetPull(Position) * kNoiseForce;
    }

    const PushShare Share(m_Emitter.m_TurbulenceKept, Seconds);
    Particle.m_Push = Particle.m_Push * Share.m_Kept + Force * Share.m_Times;
    Speed = Speed + Particle.m_Push;
}

void CEffectPartsBase::UpdateParticle(CParticleStatus& Particle, float Seconds)
{
    if (m_Emitter.m_Path != EmitterRecord::Path_Rigid)
    {
        const CurvePlace Place = Particle.GetCurvePlace();
        Vector4 Position = GetTranslation(Particle.m_Transform);
        Vector4 Speed = GetSpeed(Particle, Place, Seconds);

        TurnParticle(Particle, Place, Speed, Seconds);
        PushParticle(Particle, Place, Position, Speed, Seconds);

        Position = Position + Speed * m_Effect.GetScale() * Seconds;

        if (m_Particle.m_bWorld == 0 && m_Emitter.m_PlaceCurves[0] >= 0 && m_Emitter.m_Path == EmitterRecord::Path_None)
        {
            Position.m_X *= EvaluateOrOne(m_Emitter.m_PlaceCurves[0], Place);
            Position.m_Y *= EvaluateOrOne(m_Emitter.m_PlaceCurves[1], Place);
            Position.m_Z *= EvaluateOrOne(m_Emitter.m_PlaceCurves[2], Place);
        }

        SetTranslation(Particle.m_Transform, Position);
    }

    Particle.m_MovedTime += Seconds;
    OnMoved(Particle, Seconds);
    m_bHasMoved = true;

    for (uint32_t Index = 0; Index < ParticleRecord::kChildCount; ++Index)
    {
        CEffect* const Child = m_Manager.Find(Particle.m_Children[Index]);

        if (Child == nullptr)
        {
            continue;
        }

        if (Child->IsFinished())
        {
            Particle.m_Children[Index] = {};
        }
        else if (m_Particle.m_bChildFollows[Index] != 0)
        {
            Child->SetTransform(GetChildTransform(Particle));
            Child->Inherit(m_Effect);
        }
    }
}

CMatrix CEffectPartsBase::GetChildTransform(const CParticleStatus& Particle) const
{
    const int32_t Facing = m_Particle.m_Facing;
    CMatrix Transform = Particle.m_Transform;

    if (Facing == ParticleRecord::Facing_SpaceAxis)
    {
        // The emitter gives the place alone. It is turned before that, so by its axes in the emitter; retail does the same.
        Transform = TurnAboutAxis(Transform);

        if (m_Particle.m_bWorld == 0)
        {
            SetTranslation(Transform, TransformPoint(m_World, GetTranslation(Transform)));
        }

        return Transform;
    }

    if (HasScreenAngle(Facing))
    {
        const CMatrix& Billboard = m_Manager.GetBillboard(Facing == ParticleRecord::Facing_CameraUpright);
        const Vector4 Place = GetTranslation(Transform);

        if (Facing == ParticleRecord::Facing_SpaceCamera)
        {
            Transform = Multiply(Billboard, Transform);
        }
        else
        {
            Transform = Particle.m_ScreenAngles[0] == 0.0f ? Billboard : Multiply(Billboard, MakeTurnZ(Particle.m_ScreenAngles[0]));
        }

        SetTranslation(Transform, m_Particle.m_bWorld != 0 ? Place : TransformPoint(m_World, Place));

        return Transform;
    }

    return m_Particle.m_bWorld != 0 ? Transform : Multiply(m_World, Transform);
}

void CEffectPartsBase::StartChildren(void)
{
    if (!m_bBears || !HasChildren())
    {
        return;
    }

    for (int32_t Index = m_Head; Index >= 0; Index = m_Storage[static_cast<size_t>(Index)].m_Next)
    {
        CParticleStatus& Particle = m_Storage[static_cast<size_t>(Index)];

        // What has no delay starts together with the particle.
        const bool bIsBorn = Particle.m_Age == 0.0f && m_Manager.IsHeld(m_Effect);
        const float Age = bIsBorn ? std::numeric_limits<float>::epsilon() : Particle.m_Age;

        for (uint32_t Number = 0; Number < ParticleRecord::kChildCount; ++Number)
        {
            const int32_t Child = m_Particle.m_ChildEffects[Number];

            if (Child < 0 || !(Age > Particle.m_ChildTimers[Number]))
            {
                continue;
            }

            const float Interval = m_Particle.m_ChildIntervals[Number];
            const float Spread = m_Particle.m_ChildIntervalSpreads[Number];
            float& Timer = Particle.m_ChildTimers[Number];
            Timer = Interval <= 0.0f ? Particle.m_Life + kChildNever : GetRandom().DrawAround(Spread) + Interval + Timer;

            const eft::EffectRecord* const Record = m_File.GetEffect(Child);
            const bool bHeld = m_Particle.m_bChildFollows[Number] != 0 || (Record != nullptr && Record->m_bLoops != 0);

            if (bHeld && m_Manager.Find(Particle.m_Children[Number]) != nullptr)
            {
                continue;
            }

            const CEffectHandle Parent = bHeld ? m_Effect.GetHandle() : CEffectHandle();
            const CEffectHandle Started = m_Manager.CreateChild(m_File, Child, GetChildTransform(Particle), Parent);

            if (CEffect* const Effect = m_Manager.Find(Started))
            {
                Effect->Inherit(m_Effect);
            }

            if (bHeld)
            {
                Particle.m_Children[Number] = Started;
            }
        }
    }
}

} // namespace tp::effect_lib
