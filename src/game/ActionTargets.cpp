#include "game/ActionTargets.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CGameTask.h"
#include "game/ScriptCallbacks.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr int kForwardColumn = 2;

/** @brief The way from one to the other on the ground. */
static CVector GetFlatWay(const CMatrix& From, const CMatrix& To) noexcept
{
    CVector Way = To.GetColumn(tp::K_MATH::kTranslationColumn) - From.GetColumn(tp::K_MATH::kTranslationColumn);
    Way.m_Y = 0.0f;

    return Way;
}

static float GetFlatLength(const CVector& Way) noexcept
{
    return sqrtf(Way.m_X * Way.m_X + Way.m_Z * Way.m_Z);
}

bool ActionTarget::IsInReach(const CMatrix& Player, float PlayerRadius) const noexcept
{
    const CVector Way = GetFlatWay(Player, m_Place);
    const float Distance = GetFlatLength(Way);
    const CVector Direction = Distance > 0.0f ? Way * (1.0f / Distance) : Way;

    const CVector PlayerForward = Player.GetColumn(kForwardColumn);
    const CVector Forward = m_Place.GetColumn(kForwardColumn);
    const float PlayerFacing = PlayerForward.m_X * Direction.m_X + PlayerForward.m_Z * Direction.m_Z;
    const float Ahead = -(Forward.m_X * Direction.m_X + Forward.m_Z * Direction.m_Z);
    const float Aside = Forward.m_Z * Direction.m_X - Forward.m_X * Direction.m_Z;
    const float Facing = m_bHasFourSides ? std::max(std::fabs(Ahead), std::fabs(Aside)) : Ahead;

    const float Height = fabsf(m_Place.GetColumn(tp::K_MATH::kTranslationColumn).m_Y -
                               Player.GetColumn(tp::K_MATH::kTranslationColumn).m_Y);
    const float Reach = m_Reach + PlayerRadius;

    // Somebody who is seen from the side may stand a little behind the player.
    static constexpr float kWidestAngle = 100.0f * std::numbers::pi_v<float> / 180.0f;
    static const float kLeastFacingFromSide = std::cos(kWidestAngle);
    const bool IsBesidePlayer = CGameTask::GetInstance().IsSideView() && m_Id == kNoId;
    const float LeastPlayerFacing = IsBesidePlayer ? std::min(m_LeastPlayerFacing, kLeastFacingFromSide) : m_LeastPlayerFacing;

    return PlayerFacing >= LeastPlayerFacing && Facing >= m_LeastFacing && (Reach < 0.0f || Reach >= Distance) &&
           (m_ReachUp < 0.0f || m_ReachUp >= Height);
}

ActionTargets& ActionTargets::GetInstance(void)
{
    static ActionTargets s_Instance;

    return s_Instance;
}

void ActionTargets::Add(const ActionTarget& New)
{
    if (m_Targets.size() < kCapacity)
    {
        m_Targets.push_back(New);
    }
}

void ActionTargets::Remove(int32_t Id)
{
    std::erase_if(m_Targets, [Id](const ActionTarget& Target) { return Target.m_Id == Id; });
    m_Current = kNone; // Update finds the next
}

void ActionTargets::RemoveOf(const CActor::Handle& Actor)
{
    std::erase_if(m_Targets,
                  [&Actor](const ActionTarget& Target) { return Target.m_Id == ActionTarget::kNoId && Target.m_Actor == Actor; });
    m_Current = kNone;
}

void ActionTargets::Clear(void) noexcept
{
    m_Targets.clear();
    m_Current = kNone;
}

void ActionTargets::Update(const CMatrix* pPlayer, float PlayerRadius, bool IsPaused) noexcept
{
    float Nearest = 0.0f;
    m_Current = kNone;

    // Whoever is gone cannot be used any more.
    std::erase_if(m_Targets,
                  [](const ActionTarget& Target)
                  {
                      const CActor* const pActor = CActor::Find(Target.m_Actor);

                      return Target.m_Id == ActionTarget::kNoId && (pActor == nullptr || pActor->IsDead());
                  });

    if (pPlayer == nullptr || IsPaused)
    {
        return;
    }

    for (ActionTarget& Target : m_Targets)
    {
        if (const CActor* const pActor = Target.m_Id == ActionTarget::kNoId ? CActor::Find(Target.m_Actor) : nullptr)
        {
            Target.m_Place = pActor->GetMatrix(); // retail takes the bone 0x28 of it
        }
    }

    for (size_t Index = 0; Index < m_Targets.size(); ++Index)
    {
        const float Distance = GetFlatLength(GetFlatWay(*pPlayer, m_Targets[Index].m_Place));

        if ((m_Current == kNone || Distance < Nearest) && m_Targets[Index].IsInReach(*pPlayer, PlayerRadius))
        {
            m_Current = Index;
            Nearest = Distance;
        }
    }
}

const ActionTarget* ActionTargets::GetCurrent(void) const noexcept
{
    return m_Current != kNone ? &m_Targets[m_Current] : nullptr;
}

bool ActionTargets::Press(CActor* pPlayer)
{
    if (m_Current == kNone)
    {
        return false;
    }

    const ActionTarget Used = m_Targets[m_Current];

    if (Used.m_Id != ActionTarget::kNoId)
    {
        ScriptCallbacks::GetInstance().AnnounceUse(Used.m_Id);
    }
    else if (CActor* const pActor = CActor::Find(Used.m_Actor))
    {
        pActor->HandleMessage({ ActorMessage::kUsed, pPlayer, Used.m_Symbol });
    }

    // Whoever has heard of it may have taken it away, or put others there.
    const auto IsUsed = [&Used](const ActionTarget& Next) { return Next.m_Id == Used.m_Id && Next.m_Actor == Used.m_Actor; };

    if (const auto Found = std::find_if(m_Targets.begin(), m_Targets.end(), IsUsed); Found != m_Targets.end() && !Used.m_bStaysAfterUse)
    {
        m_Targets.erase(Found);
    }

    m_Current = kNone;

    return true;
}
