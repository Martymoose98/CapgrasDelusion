#include "game/CActor.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "game/TaskSound.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr CVector kNowhere = {};

static bool IsZero(const CVector& Vector) noexcept { return Vector.m_X == 0.0f && Vector.m_Y == 0.0f && Vector.m_Z == 0.0f; }

CActor::HandleMan& CActor::GetHandles(void)
{
    static HandleMan s_Handles;

    return s_Handles;
}

CActor::CActor(void) : m_Handle(GetHandles().Allocate(*this)) {}

CActor::~CActor(void) { GetHandles().Release(m_Handle); }

bool CActor::Execute(float Seconds)
{
    ExecuteFirst(Seconds);

    return ExecuteSecond(Seconds) && ExecuteThird(Seconds) && ExecuteFourth(Seconds);
}

/** @brief Not built: the two lists of values on their way somewhere, at +0x1F8 and +0x210. */
void CActor::ExecuteFirst(float Seconds)
{
    m_StopTime_maybe = std::max(0.0f, m_StopTime_maybe - Seconds);
    m_Way = kNowhere;
    m_bHasWay = false;

    if (!IsZero(m_NextWay))
    {
        SetWay(m_NextWay);
        m_NextWay = kNowhere;
    }
}

void CActor::CollideWithLevel(void)
{
    if (m_bHasWay)
    {
        capgras::NotBuilt(0x1400DC360, "the way of an actor against the level; it goes through walls");
    }
}

void CActor::SetWay(const CVector& Way) noexcept
{
    m_Way = Way;
    m_bHasWay = true;
}

/** @brief Not built: slot 21, which holds some classes back. Retail also finds the actor's new place in the grid of actors. */
void CActor::ApplyWay(void) noexcept
{
    if (m_bHasWay)
    {
        m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition() + m_Way);
    }

    m_LastWay = m_bHasWay ? m_Way : kNowhere;
    m_Way = m_bHasWay ? kNowhere : m_Way;
    m_bHasWay = false;

    RememberMatrix();
}

void CActor::RememberMatrix(void) noexcept
{
    m_LastMatrices[m_NextMatrix] = m_Matrix;
    m_NextMatrix = (m_NextMatrix + 1) % m_LastMatrices.size();
}

void CActor::SetMatrix(const CMatrix& Matrix) noexcept
{
    m_bHasWay = true;
    m_Matrix = Matrix;
}

void CActor::SetPosition(const CVector& Position) noexcept
{
    m_bHasWay = true;
    m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Position);
}

void CActor::PlaceAt(const CMatrix& Matrix, bool OnFloor)
{
    static constexpr float kDepth = 500.0f;
    static constexpr float kAbove = 0.05f;

    m_Floor.m_bHit = false;
    m_Floor.m_Owner.m_Serial = 0;
    m_Floor.m_Instance = 0;
    m_Floor.m_Face = -1;

    SetMatrix(Matrix);

    if (OnFloor)
    {
        PutOnFloor(kDepth, false, kAbove);
    }
    else if (const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(GetPosition(), kAbove, kDepth); Below.m_bHit)
    {
        m_FloorPoint = Below.m_Point;
        m_FloorNormal = Below.m_Normal;
        const CVector Way = Below.m_Point - GetPosition();
        m_FloorDistance = sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z);
    }

    m_LastMatrices.fill(m_Matrix);
    m_NextMatrix = 0;
}

bool CActor::PutOnFloor(float Depth, bool Always, float Above)
{
    const bool WasInAir = IsInAir();
    const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(GetPosition(), Above, Depth);

    if (Below.m_bHit)
    {
        m_Floor = Below;
    }
    else if (!Always || !m_Floor.m_bHit)
    {
        return false;
    }

    SetPosition(m_Floor.m_Point);
    m_FloorPoint = m_Floor.m_Point;
    m_FloorNormal = m_Floor.m_Normal;
    m_FloorDistance = 0.0f;

    if (WasInAir)
    {
        OnLanding(m_Floor);
    }

    return true;
}

uint32_t CActor::GetWallGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) |
           ToMask(CollisionGroup::ComputerWall);
}

uint32_t CActor::GetCeilingGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) | ToMask(CollisionGroup::ComputerWall);
}

void CActor::Die(void) noexcept
{
    static constexpr int32_t kDeadFrames = 5;

    m_DeadFrames = kDeadFrames;
}

// ---- What is heard of it ---------------------------------------------------------------------------------------------------------

SoundHandle CActor::PlaySe(const char* Name, float Volume, float Seconds)
{
    if (!TaskSound::GetInstance().IsRunning())
    {
        return {};
    }

    if (!m_pSound)
    {
        m_pSound = std::make_unique<tp::sound::GameObject>("ActorSoundObject");
        UpdateSound();
    }

    return CAudioMan::GetInstance().PlaySe(Name, *m_pSound, Volume, Seconds);
}

void CActor::UpdateSound(void)
{
    static constexpr int kUpColumn = 1;
    static constexpr int kFrontColumn = 2;

    if (m_pSound)
    {
        m_pSound->SetPosition(GetPosition(), m_Matrix.GetColumn(kFrontColumn), m_Matrix.GetColumn(kUpColumn));
    }
}
