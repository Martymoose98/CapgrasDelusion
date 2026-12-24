#include "game/ActorMovement.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <span>
#include <utility>

#include "capgras/ByteRange.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CActor.h"
#include "game/PlayableManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

using tp::K_MATH::CVector;

static constexpr const char* kPack = "param/xon/actor_movement_param"; // 0x14110C718
static constexpr const char* kFile = "actor_movement_param.bxon";
static constexpr const char* kDefaultRow = "default";

void ActorMovement::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

void ActorMovement::Finalize(void) noexcept
{
    Clear();
    m_Files.Reset();
}

void ActorMovement::BeginMap(std::string_view Map)
{
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kFile))) : nullptr;
    const auto* const pTable = pFile != nullptr ? pFile->GetPayload<ActorStageMoveParamPackage>() : nullptr;

    if (pTable == nullptr ||
        !capgras::ByteRange(pFile->GetHeader().data(), pFile->GetHeader().size()).ContainsArray(pTable->m_Rows.Get(), pTable->m_RowCount))
    {
        return;
    }

    std::string Name(Map);
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(std::tolower(Letter)); });

    const std::span Rows(pTable->m_Rows.Get(), pTable->m_RowCount);

    for (const std::string& Wanted : { Name, std::string(kDefaultRow) })
    {
        const auto Found = std::find_if(Rows.begin(), Rows.end(), [&Wanted](const auto& Row) { return Wanted == Row.m_Map.Get(); });

        if (Found != Rows.end())
        {
            TakeRow(*Found);

            return;
        }
    }
}

void ActorMovement::TakeRow(const ActorStageMoveParam& Row) noexcept
{
    m_MostMoves = static_cast<size_t>(std::max(Row.m_MostMoves, 0));
    m_Neighbours = static_cast<size_t>(std::max(Row.m_Neighbours, 0));
    m_SortedCount = static_cast<size_t>(std::max(Row.m_SortedCount, 0));
}

void ActorMovement::Begin(std::vector<CActor*> Actors, const CVector& PlayerPlace)
{
    m_Actors = std::move(Actors);
    m_MoveCount = 0;
    Sort(PlayerPlace);
}

void ActorMovement::Forget(const CActor& Actor) noexcept
{
    std::replace(m_Actors.begin(), m_Actors.end(), const_cast<CActor*>(&Actor), static_cast<CActor*>(nullptr));
}

/**
 * @brief The nearest ones in order, and after them the others as they come. The square of the distance, less the radius, is retail's own
 * measure. Not built: slot 24, with which an actor counts as ten nearer.
 */
void ActorMovement::Sort(const CVector& PlayerPlace)
{
    struct Entry
    {
        float m_Distance;
        CActor* m_pActor;
    };

    std::vector<Entry> List;
    std::transform(m_Actors.begin(), m_Actors.end(), std::back_inserter(List),
                   [&PlayerPlace](CActor* pActor)
                   {
                       const CVector Between = PlayerPlace - pActor->GetPosition();

                       return Entry{ tp::K_MATH::DotProduct(Between, Between) - pActor->GetRadius(), pActor };
                   });

    const auto IsNearer = [](const Entry& Left, const Entry& Right) { return Left.m_Distance < Right.m_Distance; };
    const size_t Sorted = std::min(List.size(), m_SortedCount);
    std::stable_sort(List.begin(), List.begin() + static_cast<ptrdiff_t>(Sorted), IsNearer);

    for (size_t Index = Sorted; Index < List.size() && Sorted > 0; ++Index)
    {
        if (!IsNearer(List[Index], List[Sorted - 1]))
        {
            continue;
        }

        std::swap(List[Index], List[Sorted - 1]);

        for (size_t Place = Sorted - 1; Place > 0 && IsNearer(List[Place], List[Place - 1]); --Place)
        {
            std::swap(List[Place], List[Place - 1]);
        }
    }

    std::transform(List.begin(), List.end(), m_Actors.begin(), [](const Entry& Which) { return Which.m_pActor; });
}

CActor* ActorMovement::FindInWay(size_t Index, float Radius, size_t Neighbours, bool OnlyAhead) const
{
    const CActor& Mover = *m_Actors[Index];
    const CVector Center = Mover.GetWaist() + Mover.GetWay();
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer != nullptr && pPlayer != &Mover && pPlayer->IsActive() && pPlayer->IsSolid() && pPlayer->IsTouching(Center, Radius))
    {
        return pPlayer;
    }

    const size_t First = Index - std::min(Index, Neighbours);
    const size_t End = std::min(Index + Neighbours + 1, m_Actors.size());

    for (size_t Place = First; Place < End; ++Place)
    {
        CActor* const pOther = m_Actors[Place];

        if (pOther == nullptr || pOther == &Mover || !pOther->IsSolid() || !pOther->IsTouching(Center, Radius))
        {
            continue;
        }

        if (!OnlyAhead || tp::K_MATH::DotProduct(pOther->GetPosition() - Mover.GetPosition(), Mover.GetWay()) > 0.0f)
        {
            return pOther;
        }
    }

    return nullptr;
}

void ActorMovement::TellWhoIsNear(size_t Index) const
{
    CActor& Who = *m_Actors[Index];
    const float Distance = Who.GetNearDistance();

    if (Distance <= 0.0f)
    {
        return;
    }

    const CVector Center = Who.GetWaist();
    CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    const auto Tell = [&](CActor* pOther)
    {
        if (pOther != nullptr && pOther != &Who && pOther->IsActive() && pOther->IsTouching(Center, Distance))
        {
            Who.OnNear(*pOther);
        }
    };

    Tell(pPlayer);
    const size_t First = Index - std::min(Index, m_Neighbours);
    const size_t End = std::min(Index + m_Neighbours + 1, m_Actors.size());

    for (size_t Place = First; Place < End; ++Place)
    {
        if (m_Actors[Place] != pPlayer)
        {
            Tell(m_Actors[Place]);
        }
    }
}

bool ActorMovement::GiveWay(size_t Index)
{
    static constexpr float kLeastRise = 0.01f; // 0x140D4F030

    CActor& Mover = *m_Actors[Index];
    const float Radius = Mover.GetRadius();

    // Beside the first one, but no further than it wanted to go.
    if (CActor* const pOther = FindInWay(Index, Radius, m_Neighbours, true))
    {
        Mover.OnBlocked(*pOther);

        const CVector Waist = Mover.GetWaist();
        CVector Center = Waist + Mover.GetWay();

        if (pOther->PushOut(Center, Radius, !Mover.IsInAir()))
        {
            const float Wanted = tp::K_MATH::GetLength(Mover.GetWay());
            const CVector Way = Center - Waist;
            Mover.SetWay(tp::K_MATH::GetLength(Way) > Wanted ? tp::K_MATH::GetDirection(Way) * Wanted : Way);
        }
    }

    CActor* const pStill = FindInWay(Index, Radius, m_Neighbours, true);

    if (pStill == nullptr)
    {
        return true;
    }

    // Somebody is there, too: it stops, but falls and climbs on.
    Mover.OnBlocked(*pStill);
    const float Rise = Mover.GetWay().m_Y;
    Mover.DropWay();
    Mover.OnTouch(*pStill);

    if (Mover.IsClimbing_maybe() || std::abs(Rise) <= kLeastRise)
    {
        return false;
    }

    Mover.SetWay({ 0.0f, Rise, 0.0f });

    return true;
}

void ActorMovement::Move(size_t Index, float Seconds, uint32_t Frame)
{
    static constexpr float kLeastWay = 0.001f;
    static constexpr float kWider = 1.6f; // of who goes through others: it only hears who is near
    static constexpr size_t kFewNeighbours = 4;

    TellWhoIsNear(Index);
    CActor& Mover = *m_Actors[Index];

    if (tp::K_MATH::GetLength(Mover.GetWay()) < kLeastWay && !Mover.IsInAir())
    {
        Mover.DropWay();
    }

    if (m_MoveCount >= m_MostMoves && !Mover.IsInAir())
    {
        Mover.DropWay();

        return;
    }

    if (Mover.KeepsOthersOut())
    {
        if (!GiveWay(Index))
        {
            return;
        }
    }
    else if (CActor* const pOther = FindInWay(Index, Mover.GetRadius() * kWider, kFewNeighbours, false))
    {
        Mover.OnTouch(*pOther);
    }

    Mover.CollideWithLevel(Seconds, Frame);
    Mover.ApplyWay();
    ++m_MoveCount;
}
