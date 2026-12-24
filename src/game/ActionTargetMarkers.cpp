#include "game/ActionTargetMarkers.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>
#include <utility>

#include "game/ActorPlayable.h"
#include "game/CActorHumanNpc.h"
#include "game/CActorModelBase.h"
#include "game/CCamera.h"
#include "game/CGameTask.h"
#include "game/CTalkWindow.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "game/SystemSettings.h"

using tp::effect_lib::CEffect;
using tp::effect_lib::CEffectHandle;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr uint32_t kNoEffect = 0;

/** @brief The scripts' numbers of the markers that are treated in a way of their own. The rest only differ by what the button does. */
enum Symbol : int32_t
{
    Symbol_Talk = 0,
    Symbol_Open = 1,
    Symbol_FirstGlittering = 16, // a thing that lies there glitters also from farther away,
    Symbol_LastGlittering = 18,  // up to this one
    Symbol_Count = 19,
};

static constexpr CVector kOverThing = { 0.0f, 0.2f, 0.0f }; // 0x140AF7590, where a thing glitters

static bool Glitters(int32_t Which) noexcept { return Which >= Symbol_FirstGlittering && Which <= Symbol_LastGlittering; }

struct ActionTargetMarkers::Look
{
    std::array<uint32_t, kEffects> m_Usual;
    std::array<uint32_t, kEffects> m_FromAbove;
};

ActionTargetMarkers& ActionTargetMarkers::GetInstance(void)
{
    static ActionTargetMarkers s_Instance;

    return s_Instance;
}

int32_t ActionTargetMarkers::GetActionText(int32_t Symbol) noexcept
{
    static constexpr int32_t kTexts[Symbol_Count] = { 11000000, 11000100, 11000400, 11000800, 11001100, 11001100, 11000200,
                                                      11000300, 11000900, 11001000, 11001400, 0,        11001200, 11001300,
                                                      0,        0,        11000200, 11000800, 11000300 };

    return Symbol >= 0 && Symbol < Symbol_Count ? kTexts[Symbol] : 0;
}

float ActionTargetMarkers::GetSize(float CameraDistance, float Limit) noexcept
{
    static constexpr float kUsualUpTo = 10.0f; // 0x140AC06B0

    return std::min(std::max(CameraDistance / kUsualUpTo, 1.0f), Limit);
}

/** @brief The rows from 0x140B81690 on, and for people and the like those from 0x140B81B50 on, by what they have to say. */
const ActionTargetMarkers::Look* ActionTargetMarkers::FindLook(const ActionTarget& Target)
{
    static constexpr Look kThing = { { 151, 432 }, { 564, 565 } };
    static constexpr Look kSavePlace = { { 614, 432 }, { 564, 565 } };
    static constexpr Look kTalk = { { 188, kNoEffect }, { 567, kNoEffect } };
    static constexpr Look kStory = { { 187, kNoEffect }, { 566, kNoEffect } };
    static constexpr Look kShop = { { 10188, kNoEffect }, { 10190, kNoEffect } };
    static constexpr int32_t kSavePlaceSymbol = 12;
    static constexpr int32_t kUnseen[] = { 11, 14 };
    static constexpr int32_t kByButton = 0;

    if (Target.m_Symbol == Symbol_Talk)
    {
        const CActor* const pActor = Target.m_Id == ActionTarget::kNoId ? CActor::Find(Target.m_Actor) : nullptr;
        const auto* const pPerson = dynamic_cast<const CActorHumanNpc*>(pActor);

        if (pPerson == nullptr)
        {
            return &kTalk;
        }

        // Not built: a fifth look, for the talks of a kind that was not found.
        const bool HasFunction = !pPerson->GetTalkCallback(kByButton).m_Function.empty();
        const bool IsFar = CTalkWindow::GetInstance().GetReach(pPerson->GetTalk(kByButton)) == TalkRecord::Reach::Far;

        return HasFunction || IsFar ? &kStory : pPerson->GetShop() ? &kShop : &kTalk;
    }

    if (Target.m_Symbol < 0 || Target.m_Symbol >= Symbol_Count || std::ranges::find(kUnseen, Target.m_Symbol) != std::end(kUnseen))
    {
        return nullptr;
    }

    return Target.m_Symbol == kSavePlaceSymbol ? &kSavePlace : &kThing;
}

/** @brief 0x14035F8A0, and for doors a part of 0x14035E1E0 (read): over the side of it on which the player is. */
CVector ActionTargetMarkers::FindPlace(const ActionTarget& Target, const CVector& Player)
{
    static constexpr float kOverDoor = 2.0f;
    static constexpr int32_t kPartBehind = 1; // of a door's model
    static constexpr int32_t kPartBefore = 2;

    const CActor* const pActor = Target.m_Id == ActionTarget::kNoId ? CActor::Find(Target.m_Actor) : nullptr;

    if (pActor == nullptr)
    {
        return Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) + CVector{ 0.0f, Target.m_MarkerHeight, 0.0f };
    }

    if (const auto* const pDoor = Target.m_Symbol == Symbol_Open ? dynamic_cast<const CActorModelBase*>(pActor) : nullptr)
    {
        const CVector Way = Player - pDoor->GetPosition();
        const CVector Ahead = pDoor->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
        const bool IsBefore = Way.m_X * Ahead.m_X + Way.m_Z * Ahead.m_Z > 0.0f;
        const CMatrix Part = pDoor->GetPartPlace(IsBefore ? kPartBefore : kPartBehind);

        return Part.GetColumn(tp::K_MATH::kTranslationColumn) + CVector{ 0.0f, kOverDoor, 0.0f };
    }

    return pActor->GetMarkerPlace();
}

ActionTargetMarkers::Marker& ActionTargetMarkers::FindMarker(const ActionTarget& Target)
{
    const auto IsIts = [&Target](const Marker& Next) { return Next.m_Id == Target.m_Id && Next.m_Actor == Target.m_Actor; };

    if (const auto Found = std::ranges::find_if(m_Markers, IsIts); Found != m_Markers.end())
    {
        return *Found;
    }

    m_Markers.push_back({ .m_Id = Target.m_Id, .m_Actor = Target.m_Actor });

    return m_Markers.back();
}

void ActionTargetMarkers::Stop(Marker& Which, bool AtOnce) noexcept
{
    for (size_t Index = 0; Index < kEffects; ++Index)
    {
        if (std::exchange(Which.m_Numbers[Index], kNoEffect) != kNoEffect)
        {
            SnowEffectMan::GetInstance().Stop(std::exchange(Which.m_Effects[Index], {}), AtOnce);
        }
    }
}

bool ActionTargetMarkers::Start(Marker& Which, size_t Index, uint32_t Number, const CMatrix& Place)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if (Which.m_Numbers[Index] == Number && (Number == kNoEffect || Effects.IsPlaying(Which.m_Effects[Index])))
    {
        return false;
    }

    if (Which.m_Numbers[Index] != kNoEffect)
    {
        Effects.Stop(Which.m_Effects[Index], false);
    }

    Which.m_Numbers[Index] = Number;
    Which.m_Effects[Index] = Number != kNoEffect ? Effects.CreateByNumber(Number, Place) : CEffectHandle();

    return Number != kNoEffect;
}

void ActionTargetMarkers::Show(Marker& Which, const ActionTarget& Target, const Look& How, const CVector& Player, bool IsUsable,
                               float Seconds)
{
    using Colour = tp::effect_lib::Vector4;

    static constexpr float kSteep = -0.8f;             // 0x140B77020: the camera looks down
    static constexpr float kComeSeconds = 10.0f / 60.0f; // retail counts ten frames
    static constexpr float kGamma = 2.2f;              // 0x140D4F09C
    static constexpr float kFull = 255.0f;

    // In bytes, as in the rows. The second effect is only seen within reach.
    static constexpr float kUsable[static_cast<size_t>(Colours::Count)][4] = {
        { 0xFF, 0x90, 0x00, 0xFF }, { 0xFF, 0xA8, 0x44, 0xFF }, { 0xF0, 0x64, 0x00, 0xFF }
    };
    static constexpr float kUsableOther[4] = { 0xFF, 0x90, 0x00, 0xFF };

    const CMatrix Camera = CameraManager::GetInstance().GetMatrix();
    const bool IsFromAbove = Camera.GetColumn(tp::K_MATH::kForwardColumn).m_Y < kSteep;
    const std::array<uint32_t, kEffects>& Numbers = IsFromAbove ? How.m_FromAbove : How.m_Usual;

    CVector Point = FindPlace(Target, Player);
    const CVector ToCamera = Camera.GetColumn(tp::K_MATH::kTranslationColumn) - Point;
    const float Size = GetSize(tp::K_MATH::GetLength(ToCamera), m_bHasScriptLimit ? m_ScriptLimit : kUsualLimit);
    CMatrix Place;

    // Over people it is a picture that faces the camera.
    if (Target.m_Symbol == Symbol_Talk)
    {
        static constexpr float kNearer = 1.1f; // 0x140AEA070

        Place = Camera;
        Point = CGameTask::GetInstance().IsSideView() ? Point + tp::K_MATH::GetDirection(ToCamera) * kNearer : Point;
    }

    Place.SetColumn(tp::K_MATH::kTranslationColumn, Point);

    // Both at once, so that they go together.
    if (Start(Which, 0, Numbers[0], Place))
    {
        Start(Which, 1, kNoEffect, Place);
        Which.m_Seconds = 0.0f;
    }

    Start(Which, 1, Numbers[1], Place);

    Which.m_Seconds += Seconds;
    const float Share = std::min(Which.m_Seconds / kComeSeconds, 1.0f);
    const bool IsShown = SystemSettings::GetInstance().ShowsHud();

    const auto Take = [Share](const float (&Bytes)[4]) -> Colour
    {
        return { std::pow(Bytes[0] / kFull, kGamma), std::pow(Bytes[1] / kFull, kGamma), std::pow(Bytes[2] / kFull, kGamma),
                 Bytes[3] / kFull * Share };
    };

    const Colour Colors[kEffects] = { IsUsable ? Take(kUsable[static_cast<size_t>(m_Colours)]) : Colour{ 1.0f, 1.0f, 1.0f, Share },
                                      IsUsable ? Take(kUsableOther) : Colour{ 0.0f, 0.0f, 0.0f, 0.0f } };

    // The second one of a thing that glitters stays with the thing.
    CMatrix OtherPlace = Place;

    if (Glitters(Target.m_Symbol))
    {
        OtherPlace.SetColumn(tp::K_MATH::kTranslationColumn, Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) + kOverThing);
    }

    for (size_t Index = 0; Index < kEffects; ++Index)
    {
        if (CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Which.m_Effects[Index]))
        {
            pEffect->SetTransform(Index == 0 ? Place : OtherPlace);
            pEffect->SetScale({ Size, Size, Size, Size });
            pEffect->SetColor(Colors[Index]);
            pEffect->SetShown(IsShown);
        }
    }
}

void ActionTargetMarkers::Glitter(Marker& Which, const ActionTarget& Target)
{
    static constexpr uint32_t kGlitter = 35;

    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) + kOverThing);
    Start(Which, 0, kNoEffect, Place);
    Start(Which, 1, kGlitter, Place);

    if (CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Which.m_Effects[1]))
    {
        pEffect->SetTransform(Place);
    }
}

void ActionTargetMarkers::Update(float Seconds, bool IsHeld)
{
    const std::span<const ActionTarget> Targets = ActionTargets::GetInstance().GetTargets();
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    const auto HasGone = [Targets](Marker& Which)
    {
        const auto IsIts = [&Which](const ActionTarget& Next) { return Next.m_Id == Which.m_Id && Next.m_Actor == Which.m_Actor; };

        if (std::ranges::any_of(Targets, IsIts))
        {
            return false;
        }

        Stop(Which, false);

        return true;
    };

    std::erase_if(m_Markers, HasGone);

    if (IsHeld || pPlayer == nullptr)
    {
        for (Marker& Next : m_Markers)
        {
            Stop(Next, true);
        }

        return;
    }

    const ActionTarget* const pCurrent = ActionTargets::GetInstance().GetCurrent();
    const CVector Player = pPlayer->GetPosition();

    for (const ActionTarget& Target : Targets)
    {
        const Look* const pLook = FindLook(Target);

        if (pLook == nullptr)
        {
            continue;
        }

        Marker& Which = FindMarker(Target);
        const float Distance = tp::K_MATH::GetLength(Target.m_Place.GetColumn(tp::K_MATH::kTranslationColumn) - Player);
        const bool IsNear = Target.m_ShowDistance < 0.0f || Distance <= Target.m_ShowDistance + pPlayer->GetRadius();

        if (&Target == pCurrent || IsNear)
        {
            Show(Which, Target, *pLook, Player, &Target == pCurrent, Seconds);
        }
        else if (Glitters(Target.m_Symbol))
        {
            Glitter(Which, Target);
        }
        else
        {
            Stop(Which, false);
        }
    }
}

void ActionTargetMarkers::Clear(void) noexcept
{
    for (Marker& Next : m_Markers)
    {
        Stop(Next, true);
    }

    m_Markers.clear();
    m_Colours = Colours::Usual;
    m_bHasScriptLimit = false;
}
