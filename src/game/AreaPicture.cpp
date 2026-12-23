#include "game/AreaPicture.h"

#include <cmath>
#include <cstdio>

#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CActorHumanNpc.h"
#include "game/CCamera.h"
#include "game/CTalkWindow.h"
#include "game/Destinations.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::Vector2;

static constexpr const char* kIconFile = "map_icon.tanda";
static constexpr const char* kPlayerSign = "player_a_icon";
static constexpr const char* kGoalSign = "target_icon";

/** @brief Three maps from this one on are the floors of one house, whose file has a picture for each. */
static constexpr int32_t kFirstFloor = 9;

void AreaPicture::Clear(void) noexcept
{
    m_pMap = nullptr;
    m_pPlayer = nullptr;
    m_pGoal = nullptr;
    m_Pictures.clear();
    m_Signs = {};
}

// ---- The picture -----------------------------------------------------------------------------------------------------------------

bool AreaPicture::Create(const AreaMap& Map, CompositionNode& Place, const tp::res::ResourcePack& Picture,
                         const tp::res::ResourcePack& Icons, const UiFont& Font)
{
    static constexpr const char* kPictures[] = { "map_img", "map_img_1", "map_img_2", "map_img_3" };
    static constexpr const char* kSignPlaces[] = { "iconset_npc", "iconset_imp_npc", "iconset_enemy", "iconset_npc_other" };
    static_assert(std::size(kSignPlaces) == static_cast<size_t>(Sign::Count));

    // The composition with everything on it is the only one in the file that has the size of its place (measured on all 36).
    std::unique_ptr<CompositionNode> Whole = CompositionNode::Create(Picture, Place.GetSize());
    Clear();

    if (!Whole)
    {
        return false;
    }

    m_pIcons = &Icons;
    m_pFont = &Font;
    m_pMap = Whole.get();
    Place.Attach(std::move(Whole));

    for (const char* const Name : kPictures)
    {
        if (NodeBase* const pPicture = m_pMap->Find(Name))
        {
            m_Pictures.push_back(pPicture);
            m_Size = pPicture->GetSize();
        }
    }

    for (size_t Kind = 0; Kind < m_Signs.size(); ++Kind)
    {
        m_Signs[Kind].m_pPlace = m_pMap->FindComposition(kSignPlaces[Kind]);
    }

    const auto AddFixed = [this](const char* Layer, const char* Composition)
    {
        CompositionNode* const pLayer = m_pMap->FindComposition(Layer);
        std::unique_ptr<CompositionNode> New = pLayer != nullptr ? CompositionNode::Create(*m_pIcons, kIconFile, Composition) : nullptr;
        CompositionNode* const pNew = New.get();

        if (pNew != nullptr)
        {
            pNew->PlayMarker("show");
            pLayer->Attach(std::move(New));
        }

        return pNew;
    };

    m_pPlayer = AddFixed(kPlayerSign, kPlayerSign);

    if (NodeBase* const pDigital = m_pPlayer != nullptr ? m_pPlayer->Find("digi_player_a_icon_img") : nullptr)
    {
        pDigital->SetVisible(false);
    }

    m_pGoal = AddFixed(kGoalSign, kGoalSign);

    // Retail asks whether there is a place to save on the map; every picture with the sign has one (inferred).
    AddFixed("save_icon", "save_icon");

    static constexpr int32_t kWaysAtMost = 5;

    for (int32_t Way = 1; Way <= kWaysAtMost; ++Way)
    {
        char Layer[32];
        snprintf(Layer, sizeof(Layer), "area_change_%02d", Way);
        AddFixed(Layer, "area_change");
    }

    WriteNames("spot_txt_", "spot_txt", Map.m_CentreNames);
    WriteNames("spot_txt_l_", "spot_txt_l", Map.m_LeftNames);
    WriteNames("spot_txt_r_", "spot_txt_r", Map.m_RightNames);

    return true;
}

void AreaPicture::WriteNames(const char* LayerPrefix, const char* Composition, const AreaMap::Names& Texts)
{
    for (size_t Index = 0; Index < Texts.size() && Texts[Index] != 0; ++Index)
    {
        char Layer[32];
        snprintf(Layer, sizeof(Layer), "%s%02zu", LayerPrefix, Index + 1);

        CompositionNode* const pLayer = m_pMap->FindComposition(Layer);
        std::unique_ptr<CompositionNode> New = pLayer != nullptr ? CompositionNode::Create(*m_pIcons, kIconFile, Composition) : nullptr;

        if (New)
        {
            m_pFont->SetText(*New, "txt", ExpandTextTags(CTextDataMan::GetInstance().Get(Texts[Index])));
            New->PlayMarker("show");
            pLayer->Attach(std::move(New));
        }
    }
}

// ---- The signs -------------------------------------------------------------------------------------------------------------------

CompositionNode* AreaPicture::AddSign(Sign Kind, const Vector2& Place)
{
    struct Look
    {
        const char* m_Composition;
        size_t m_AtMost;       // as many as the game's widget has
        const char* m_pHidden; // a layer for another occasion
    };

    static constexpr Look kLooks[] = {
        { "npc_icon", 45, "npc_icon_img" }, // the grey one of the two stays
        { "imp_npc_icon", 12, "imp_npc_icon_b_img" },
        { "enemy_icon", 45, "digi_enemy_icon_img" },
        { "player_other_icon", 12, nullptr },
    };

    static_assert(std::size(kLooks) == static_cast<size_t>(Sign::Count));

    Signs& All = m_Signs[static_cast<size_t>(Kind)];
    const Look& Wanted = kLooks[static_cast<size_t>(Kind)];

    if (All.m_pPlace == nullptr || All.m_Used == Wanted.m_AtMost)
    {
        return nullptr;
    }

    if (All.m_Used == All.m_Nodes.size())
    {
        std::unique_ptr<CompositionNode> New = CompositionNode::Create(*m_pIcons, kIconFile, Wanted.m_Composition);

        if (!New)
        {
            return nullptr;
        }

        if (NodeBase* const pHidden = Wanted.m_pHidden != nullptr ? New->Find(Wanted.m_pHidden) : nullptr)
        {
            pHidden->SetVisible(false);
        }

        New->PlayMarker("show");
        All.m_Nodes.push_back(New.get());
        All.m_pPlace->Attach(std::move(New));
    }

    CompositionNode* const pSign = All.m_Nodes[All.m_Used++];
    pSign->SetVisible(true);
    pSign->SetOffset(Place);

    return pSign;
}

void AreaPicture::ShowSigns(const AreaMap& Map, const Vector2& Centre, const Vector2* pFrame)
{
    static constexpr float kBeyond = 25.0f; // so far outside of the frame a sign can still be seen a little
    static constexpr int32_t kByButton = 0;

    for (Signs& Kind : m_Signs)
    {
        Kind.m_Used = 0;
    }

    for (const auto& pActor : ActorMan::GetInstance().GetActors())
    {
        if (!pActor->IsActive() || !pActor->IsShown() || pActor->IsDead())
        {
            continue;
        }

        const Vector2 Share = Map.GetShare(pActor->GetPosition());

        if (pFrame != nullptr && (std::abs((Share.m_X - Centre.m_X) * m_Size.m_X) > pFrame->m_X / 2 + kBeyond ||
                                  std::abs((Share.m_Y - Centre.m_Y) * m_Size.m_Y) > pFrame->m_Y / 2 + kBeyond))
        {
            continue;
        }

        const Vector2 Place = { Share.m_X * m_Size.m_X + Map.m_Offset.m_X, Share.m_Y * m_Size.m_Y + Map.m_Offset.m_Y };

        switch (pActor->GetKind())
        {
        case CActor::Kind_Enemy:
            if (const CompositionNode* const pSign = AddSign(Sign::Enemy, Place))
            {
                if (NodeBase* const pArrow = pSign->Find("enemy_icon_img"))
                {
                    pArrow->SetTurn(Map.GetTurn(pActor->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn)));
                }
            }

            break;

        case CActor::Kind_Companion:
        case CActor::Kind_Unknown10:
            AddSign(Sign::Friend, Place);
            break;

        case CActor::Kind_Person:
            if (const auto* const pPerson = dynamic_cast<const CActorHumanNpc*>(pActor.get()))
            {
                const bool HasFunction = !pPerson->GetTalkCallback(kByButton).m_Function.empty();
                const TalkRecord::Reach Reach = CTalkWindow::GetInstance().GetReach(pPerson->GetTalk(kByButton));

                if (HasFunction || Reach == TalkRecord::Reach::Far)
                {
                    AddSign(Sign::Talker, Place);
                }
                else if (Reach == TalkRecord::Reach::Near)
                {
                    AddSign(Sign::Person, Place);
                }
            }

            break;

        default:
            break;
        }
    }

    for (Signs& Kind : m_Signs)
    {
        for (size_t Index = Kind.m_Used; Index < Kind.m_Nodes.size(); ++Index)
        {
            Kind.m_Nodes[Index]->SetVisible(false);
        }
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

std::optional<Vector2> AreaPicture::GetWayToGoal(const AreaMap& Map) const noexcept
{
    const std::optional<tp::K_MATH::CVector> Goal = Destinations::GetInstance().Find(Destinations::kStory);
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (!Goal || pPlayer == nullptr)
    {
        return std::nullopt;
    }

    const Vector2 There = Map.GetShare(*Goal);
    const Vector2 Here = Map.GetShare(pPlayer->GetPosition());

    return Vector2{ (There.m_X - Here.m_X) * m_Size.m_X, (There.m_Y - Here.m_Y) * m_Size.m_Y };
}

void AreaPicture::Update(const AreaMap& Map, int32_t Number, const Vector2* pFrame)
{
    if (m_pMap == nullptr)
    {
        return;
    }

    // Without the thing that is the map there are only the signs (0x1403B66F0, read).
    const bool HasMap = GameProgress::GetInstance().GetItemCount(Map.m_Item) > 0;

    for (size_t Index = 0; Index < m_Pictures.size(); ++Index)
    {
        const bool IsFloor = m_Pictures.size() == 1 || static_cast<int32_t>(Index) == Number - kFirstFloor;
        m_Pictures[Index]->SetVisible(HasMap && IsFloor);
    }

    if (m_pGoal != nullptr)
    {
        static constexpr int32_t kMapWithLowerSign = 36; // 0x14046DBCE (read)
        static constexpr float kLower = 15.0f;

        const std::optional<tp::K_MATH::CVector> Goal = Destinations::GetInstance().Find(Destinations::kStory);
        m_pGoal->SetVisible(pFrame == nullptr && Goal.has_value());

        if (Goal)
        {
            const Vector2 Share = Map.GetShare(*Goal);
            m_pGoal->SetOffset({ Share.m_X * m_Size.m_X + Map.m_Offset.m_X,
                                 Share.m_Y * m_Size.m_Y + Map.m_Offset.m_Y + (Number == kMapWithLowerSign ? kLower : 0.0f) });
        }
    }

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        const Vector2 Share = Map.GetShare(pPlayer->GetPosition());
        const Vector2 Place = { Share.m_X * m_Size.m_X + Map.m_Offset.m_X, Share.m_Y * m_Size.m_Y + Map.m_Offset.m_Y };

        if (pFrame != nullptr)
        {
            m_pMap->SetOffset({ -Place.m_X, -Place.m_Y });
        }

        if (m_pPlayer != nullptr)
        {
            m_pPlayer->SetOffset(Place);
        }

        const auto TurnLayer = [this, &Map](const char* Layer, const tp::K_MATH::CMatrix& Looks)
        {
            if (NodeBase* const pLayer = m_pPlayer != nullptr ? m_pPlayer->Find(Layer) : nullptr)
            {
                pLayer->SetTurn(Map.GetTurn(Looks.GetColumn(tp::K_MATH::kForwardColumn)));
            }
        };

        TurnLayer("player_a_icon_img", pPlayer->GetMatrix());
        TurnLayer("view_angle", CameraManager::GetInstance().GetMatrix());
        ShowSigns(Map, Share, pFrame);
    }
}
