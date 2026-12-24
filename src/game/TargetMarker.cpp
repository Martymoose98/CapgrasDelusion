#include "game/TargetMarker.h"

#include <cmath>
#include <optional>

#include "capgras/Log.h"
#include "game/ActionMarkerRings.h"
#include "game/ActorPlayable.h"
#include "game/BattleStatus.h"
#include "game/PlayableManager.h"
#include "game/UIManager.h"

using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

static constexpr float kMoveSeconds = 0.24f; // +0x90
static constexpr Vector2 kCanvas = { 1920.0f, 1080.0f };

/** @brief Retail asks the camera for it, about the point that the player aims at. */
static bool IsInPicture(const Vector2& Point) noexcept
{
    return Point.m_X >= 0.0f && Point.m_X <= kCanvas.m_X && Point.m_Y >= 0.0f && Point.m_Y <= kCanvas.m_Y;
}

TargetMarker& TargetMarker::GetInstance(void)
{
    static TargetMarker s_Instance;

    return s_Instance;
}

void TargetMarker::SetFiles(const tp::res::ResourcePack& Battle)
{
    Finalize();
    m_Root = CompositionNode::Create(Battle, "battle.tanda", "target_marker");
    m_pAim = m_Root != nullptr ? m_Root->FindComposition("target_marker_circle") : nullptr;
    m_pLock = m_Root != nullptr ? m_Root->FindComposition("target_lock_circle") : nullptr;

    if (m_pAim == nullptr || m_pLock == nullptr)
    {
        capgras::Log("the rings on a target have not all of their layers");
        Finalize();

        return;
    }

    m_pAim->PlayMarker("hide", true);
    m_pLock->PlayMarker("hide", true);
}

void TargetMarker::Finalize(void) noexcept
{
    m_pAim = nullptr;
    m_pLock = nullptr;
    m_Root.reset();
}

float TargetMarker::GetWayLeft(float MovedSeconds, float Seconds) noexcept
{
    static constexpr float kPicturesPerSecond = 60.0f; // of retail

    return MovedSeconds < kMoveSeconds ? std::pow(1.0f - MovedSeconds / kMoveSeconds, Seconds * kPicturesPerSecond) : 0.0f;
}

bool TargetMarker::HasAimed(void)
{
    const snow::BattleStatus& Battle = snow::BattleStatus::GetInstance();

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        const bool IsBattle = Battle.GetState() != snow::BattleStatus::State::None;
        m_bHasAimed = m_bHasAimed || (IsBattle && (pPlayer->HasWeaponInHand() || pPlayer->GetMagic().IsAnyHeld()));

        if (!IsBattle && !Battle.IsForced())
        {
            m_bHasAimed = false;
        }
    }

    return m_bHasAimed;
}

void TargetMarker::SetOpen(bool IsOpen)
{
    const bool IsShown = m_bIsShown && UIManager::GetInstance().CanPlayerOpen();
    m_pAim->SetVisible(IsShown && HasAimed());
    m_pLock->SetVisible(IsShown);

    CompositionNode& Which = m_bIsLocked ? *m_pLock : *m_pAim;

    if (IsOpen && !Which.IsAtMarker("show") && !Which.IsAtMarker("change"))
    {
        Which.PlayMarker("open");
    }
    else if (!IsOpen && !Which.IsAtMarker("hide"))
    {
        Which.PlayMarker("close");
    }
}

void TargetMarker::Close(void)
{
    SetOpen(false);
    m_bIsLocked = false;
    m_bIsMoving = false;
}

Vector2 TargetMarker::MoveTo(const Vector2& Goal, float Seconds)
{
    m_MovedSeconds += m_bIsMoving ? Seconds : 0.0f;

    if (m_bIsMoving && m_MovedSeconds >= kMoveSeconds)
    {
        m_bIsMoving = false;

        if (!m_bIsLocked)
        {
            m_pAim->PlayMarker("change", true);
        }
    }

    if (!m_bIsMoving)
    {
        return Goal;
    }

    const float Left = GetWayLeft(m_MovedSeconds, Seconds);

    return { Goal.m_X + (m_Place.m_X - Goal.m_X) * Left, Goal.m_Y + (m_Place.m_Y - Goal.m_Y) * Left };
}

void TargetMarker::Update(float Seconds)
{
    if (m_Root == nullptr)
    {
        return;
    }

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const snow::TargetFinder::Target* const pTarget = pPlayer != nullptr ? pPlayer->GetTargetFinder().GetBest() : nullptr;
    const CActor* const pActor = pTarget != nullptr ? CActor::Find(pTarget->m_Actor) : nullptr;
    const std::optional<Vector2> Point =
        pActor != nullptr ? ActionMarkerRings::FindOnCanvas(pActor->GetAimMarkPlace(pTarget->m_Ball)) : std::nullopt;

    if (!Point || !IsInPicture(*Point))
    {
        // One that is there but too far away is still the one before (read); one that has left the picture is not.
        const bool IsWaiting = pPlayer != nullptr && pTarget == nullptr && pPlayer->GetTargetFinder().HasAny();
        Close();
        m_bHadTarget = m_bHadTarget && IsWaiting;
        m_Root->UpdateTree(Seconds);

        return;
    }

    if (m_Target != pTarget->m_Actor)
    {
        // From nobody it is there at once, from another one it moves over.
        m_bIsMoving = m_bIsMoving || m_bHadTarget;
        m_MovedSeconds = 0.0f;
        m_Target = pTarget->m_Actor;

        if (m_bIsLocked)
        {
            m_pLock->PlayMarker("open", true);
        }
    }

    m_bHadTarget = true;
    m_Place = MoveTo(*Point, Seconds);

    // The file has both in the middle.
    const Vector2 Offset = { m_Place.m_X - kCanvas.m_X / 2.0f, m_Place.m_Y - kCanvas.m_Y / 2.0f };
    m_pAim->SetOffset(Offset);
    m_pLock->SetOffset(Offset);

    if (pPlayer->IsLockedOn() == m_bIsLocked)
    {
        SetOpen(true);
    }
    else
    {
        m_bIsLocked = !m_bIsLocked;
        m_pAim->PlayMarker(m_bIsLocked ? "hide" : "show", true);

        if (!(m_bIsLocked ? m_pLock->IsAtMarker("show") : m_pLock->IsAtMarker("hide")))
        {
            m_pLock->PlayMarker(m_bIsLocked ? "open" : "close");
        }
    }

    m_Root->UpdateTree(Seconds);
}
