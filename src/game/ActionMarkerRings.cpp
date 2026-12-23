#include "game/ActionMarkerRings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/PlayableManager.h"

using tp::K_MATH::CVector;
using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

static constexpr Vector2 kCanvas = { 1920.0f, 1080.0f };

ActionMarkerRings& ActionMarkerRings::GetInstance(void)
{
    static ActionMarkerRings s_Instance;

    return s_Instance;
}

void ActionMarkerRings::Finalize(void) noexcept
{
    m_Rings.clear();
    m_pPack = nullptr;
}

int32_t ActionMarkerRings::CountBroken(int32_t Life, int32_t MaxLife) noexcept
{
    const auto Lost = static_cast<float>(MaxLife - Life);
    const float Part = static_cast<float>(MaxLife) / static_cast<float>(kLetters);
    int32_t Count = 0;

    while (Count < kLetters && static_cast<float>(Count + 1) * Part < Lost)
    {
        ++Count;
    }

    return Count;
}

ActionMarkerRings::Ring ActionMarkerRings::Open(ActionMarker::Size Size) const
{
    struct Group
    {
        ActionMarker::Size m_Size;
        const char* m_pName;
    };

    static constexpr Group kGroups[] = {
        { ActionMarker::Size::Small, "ca_gauge_s" },
        { ActionMarker::Size::Middle, "ca_gauge_m" },
        { ActionMarker::Size::Large, "ca_gauge_l" },
        { ActionMarker::Size::Smallest, "ca_gauge_ss" },
    };

    Ring New;
    New.m_Root = m_pPack != nullptr ? CompositionNode::Create(*m_pPack, "battle.tanda", "ca_gauge") : nullptr;

    if (New.m_Root == nullptr)
    {
        return New;
    }

    for (const Group& Next : kGroups)
    {
        if (CompositionNode* const pGroup = New.m_Root->FindComposition(Next.m_pName))
        {
            pGroup->SetVisible(Next.m_Size == Size);
            New.m_pGroup = Next.m_Size == Size ? pGroup : New.m_pGroup;
        }
    }

    if (New.m_pGroup == nullptr)
    {
        capgras::Log("the ring of a mark has not all of its layers");

        return New;
    }

    New.m_pClock = New.m_pGroup->FindComposition("clock");

    for (int32_t Letter = 0; Letter < kLetters; ++Letter)
    {
        char Name[8] = {};
        snprintf(Name, sizeof(Name), "ch_%02d", Letter + 1);
        CompositionNode* const pLetter = New.m_pGroup->FindComposition(Name);
        New.m_Letters[static_cast<size_t>(Letter)] = pLetter;

        if (pLetter != nullptr)
        {
            pLetter->PlayMarker("show");
        }
    }

    New.m_Root->PlayMarker("open");

    return New;
}

/** @brief A place of the world as the windows measure the picture, or none behind the camera. 0x1406DC4F0 (read at its callers). */
static std::optional<Vector2> FindOnCanvas(const CVector& Where) noexcept
{
    const CameraManager& Cameras = CameraManager::GetInstance();
    const CVector Local = tp::K_MATH::Transform(tp::K_MATH::Inverse(Cameras.GetMatrix()), Where);
    const float HalfHeight = Local.m_Z * std::tan(Cameras.GetState().m_VerticalFieldOfView / 2.0f);

    if (Local.m_Z <= 0.0f || HalfHeight <= 0.0f)
    {
        return std::nullopt;
    }

    const float HalfWidth = HalfHeight * kCanvas.m_X / kCanvas.m_Y;

    // The matrix has its left in the first column, and the canvas begins on the left, at the top.
    return Vector2{ (1.0f - Local.m_X / HalfWidth) * kCanvas.m_X / 2.0f, (1.0f - Local.m_Y / HalfHeight) * kCanvas.m_Y / 2.0f };
}

void ActionMarkerRings::Place(Ring& Which, const CVector& Where, float Seconds)
{
    static constexpr CVector kChest = { 0.0f, 1.0f, 0.0f };
    static constexpr float kNear = 5.0f;          // metres, on the ground
    static constexpr float kOverPlayer = 135.0f;  // on the canvas
    static constexpr float kFaintest = 0.2f;      // what is left of it before the player,
    static constexpr float kFaintestNear = 0.7f;  // and when they are near
    static constexpr float kFadePerSecond = 6.0f; // retail: a tenth in each frame

    const std::optional<Vector2> Point = FindOnCanvas(Where);
    Which.m_pGroup->SetVisible(Point.has_value());

    if (!Point)
    {
        return;
    }

    // The file has it in the middle.
    Which.m_pGroup->SetOffset({ Point->m_X - kCanvas.m_X / 2.0f, Point->m_Y - kCanvas.m_Y / 2.0f });

    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const std::optional<Vector2> Player = pPlayer != nullptr ? FindOnCanvas(pPlayer->GetPosition() + kChest) : std::nullopt;
    float Wanted = 1.0f;

    if (Player && std::hypot(Point->m_X - Player->m_X, Point->m_Y - Player->m_Y) < kOverPlayer)
    {
        const CVector Way = Where - pPlayer->GetPosition();
        Wanted = std::hypot(Way.m_X, Way.m_Z) < kNear ? kFaintestNear : kFaintest;
    }

    const float Step = kFadePerSecond * Seconds;
    Which.m_Opacity += std::clamp(Wanted - Which.m_Opacity, -Step, Step);
    Which.m_Root->SetFade(Which.m_Opacity);
}

void ActionMarkerRings::Update(float Seconds)
{
    // The clock is a composition of seven seconds, in six of which its hand goes round.
    static constexpr float kRound = 6.0f / 7.0f;

    const ActionMarkers& Marks = ActionMarkers::GetInstance();
    const std::vector<ActionMarker>& Markers = Marks.GetMarkers();
    const bool AreClosing = !m_Rings.empty() && m_Rings.front().m_Root->IsAtMarker("close");

    if (Markers.empty() && !m_Rings.empty() && !AreClosing)
    {
        for (const Ring& Next : m_Rings)
        {
            Next.m_Root->PlayMarker("close");
        }
    }
    else if (!Markers.empty() && (m_Rings.empty() || AreClosing))
    {
        m_Rings.clear();

        for (const ActionMarker& Next : Markers)
        {
            if (Ring New = Open(Next.m_Size); New.m_pGroup != nullptr)
            {
                m_Rings.push_back(std::move(New));
            }
        }
    }

    for (size_t Index = 0; Index < std::min(m_Rings.size(), Markers.size()); ++Index)
    {
        Ring& Which = m_Rings[Index];
        const ActionMarker& Mark = Markers[Index];
        Place(Which, Marks.GetPlace(Mark).GetColumn(tp::K_MATH::kTranslationColumn), Seconds);

        if (Which.m_pClock != nullptr)
        {
            Which.m_pClock->SetTimeShare(Marks.GetTimeShare() * kRound);
        }

        for (const int32_t Broken = CountBroken(Mark.m_Life, Mark.m_MaxLife); Which.m_Broken < Broken; ++Which.m_Broken)
        {
            if (CompositionNode* const pLetter = Which.m_Letters[static_cast<size_t>(Which.m_Broken)])
            {
                pLetter->PlayMarker("close");
            }
        }
    }

    for (const Ring& Next : m_Rings)
    {
        Next.m_Root->UpdateTree(Seconds);
    }

    std::erase_if(m_Rings, [](const Ring& Next) { return Next.m_Root->IsAtMarker("hide"); });
}

std::vector<const CompositionNode*> ActionMarkerRings::GetRoots(void) const
{
    std::vector<const CompositionNode*> Roots;

    for (const Ring& Next : m_Rings)
    {
        Roots.push_back(Next.m_Root.get());
    }

    return Roots;
}
