#include "game/AreaPicture.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CActorHumanNpc.h"
#include "game/CCamera.h"
#include "game/CTalkWindow.h"
#include "game/Destinations.h"
#include "game/GameProgress.h"
#include "game/PlayableManager.h"
#include "game/ScriptActors.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"
#include "game/WorldMap.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::Vector2;

static constexpr const char* kIconFile = "map_icon.tanda";
static constexpr const char* kPlayerSign = "player_a_icon";
static constexpr const char* kGoalSign = "target_icon";

/** @brief Three maps from this one on are the floors of one house, whose file has a picture for each. */
static constexpr int32_t kFirstFloor = 9;

static void SetShown(CompositionNode* pSign, bool IsShown) noexcept
{
    if (pSign != nullptr)
    {
        pSign->SetVisible(IsShown);
    }
}

void AreaPicture::Clear(void) noexcept
{
    m_pMap = nullptr;
    m_pPlayer = nullptr;
    m_pGoal = nullptr;
    m_pClient = nullptr;
    m_pSavePoint = nullptr;
    m_Ports = {};
    m_Wells = {};
    m_Shops = {};
    m_HiddenShops.reset();
    m_Pictures.clear();
    m_Signs = {};
    m_Number = AreaMap::kNone;
}

// ---- The picture -----------------------------------------------------------------------------------------------------------------

bool AreaPicture::Create(const AreaMap& Map, int32_t Number, Use For, CompositionNode& Place, const tp::res::ResourcePack& Picture,
                         const tp::res::ResourcePack& Icons, const UiFont& Font)
{
    static constexpr size_t kNameSize = 32;
    static constexpr const char* kPictures[] = { "map_img", "map_img_1", "map_img_2", "map_img_3" };
    static constexpr const char* kSignPlaces[] = { "iconset_npc", "iconset_imp_npc", "iconset_enemy", "iconset_enemy_other",
                                                   "iconset_npc_other" };
    static_assert(std::size(kSignPlaces) == static_cast<size_t>(Sign::Count));

    // The composition with everything on it is the only one in the file that has the size of its place (measured on all 36).
    std::unique_ptr<CompositionNode> Whole = CompositionNode::Create(Picture, Place.GetSize());
    Clear();

    if (!Whole)
    {
        return false;
    }

    m_Use = For;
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

    m_pPlayer = AddFixed(kPlayerSign, kPlayerSign);

    if (NodeBase* const pDigital = m_pPlayer != nullptr ? m_pPlayer->Find("digi_player_a_icon_img") : nullptr)
    {
        pDigital->SetVisible(false);
    }

    m_pGoal = AddFixed(kGoalSign, kGoalSign);

    m_pSavePoint = AddFixed("save_icon", "save_icon");

    if (For == Use::Book)
    {
        m_pClient = AddFixed("post_icon", "post_icon");
        SetShown(m_pClient, false);
    }

    // A picture has one landing place without a number, or two with one.
    static constexpr const char* kPortLayers[] = { "port_icon_01", "port_icon_02" };
    static_assert(std::size(kPortLayers) == kPorts);

    for (size_t Port = 0; Port < kPorts; ++Port)
    {
        m_Ports[Port] = AddFixed(kPortLayers[Port], "port_icon");
    }

    m_Ports[0] = m_Ports[0] == nullptr ? AddFixed("port_icon", "port_icon") : m_Ports[0];

    // In the order of the widget's parameters, by which the flags go (measured).
    static constexpr const char* kWellLayers[] = { "well_icon_02", "well_icon_03", "well_icon_04", "well_icon_01" };
    static_assert(std::size(kWellLayers) == kWells);

    for (size_t Well = 0; Well < kWells; ++Well)
    {
        m_Wells[Well] = AddFixed(kWellLayers[Well], "well_icon");
    }

    for (size_t Kind = 0; Kind < m_Shops.size(); ++Kind)
    {
        char Layer[kNameSize];
        snprintf(Layer, sizeof(Layer), "shop_icon_%02d", map_signs::GetPicture(static_cast<map_signs::Shop>(Kind)));
        m_Shops[Kind] = AddFixed(Layer, Layer);
    }

    static constexpr int32_t kWaysAtMost = 5;
    const bool IsInBook = For == Use::Book;

    for (int32_t Way = 1; Way <= kWaysAtMost; ++Way)
    {
        char Layer[kNameSize];
        snprintf(Layer, sizeof(Layer), "area_change_%02d", Way);
        SetShown(AddFixed(Layer, "area_change"), map_signs::IsWayKnown(Number, IsInBook, Way));
    }

    static constexpr const char* kNameLayers[] = { "spot_txt_", "spot_txt_l_", "spot_txt_r_" };
    static constexpr const char* kNameCompositions[] = { "spot_txt", "spot_txt_l", "spot_txt_r" };

    for (int32_t Side = 0; Side < static_cast<int32_t>(std::size(kNameLayers)); ++Side)
    {
        WriteNames(kNameLayers[Side], kNameCompositions[Side], map_signs::GetNames(Map, Number, IsInBook, Side));
    }

    return true;
}

/** @brief A sign that is there once, in a layer of its own. */
CompositionNode* AreaPicture::AddFixed(const char* Layer, const char* Composition)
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
}

void AreaPicture::ShowClient(const Vector2& Place)
{
    if (m_pClient != nullptr)
    {
        m_pClient->SetVisible(true);
        m_pClient->SetOffset({ Place.m_X - m_Size.m_X / 2.0f, Place.m_Y - m_Size.m_Y / 2.0f });
    }
}

void AreaPicture::ShowOnlyClient(const Vector2& Place)
{
    for (CompositionNode* const pOther : { m_pPlayer, m_pGoal, m_pSavePoint, m_Ports[0], m_Ports[1] })
    {
        SetShown(pOther, false);
    }

    for (CompositionNode* const pOther : m_Shops)
    {
        SetShown(pOther, false);
    }

    for (CompositionNode* const pOther : m_Wells)
    {
        SetShown(pOther, false);
    }

    ShowClient(Place);
}

Vector2 AreaPicture::GetPlace(const AreaMap& Map, const tp::K_MATH::CVector& Place) const noexcept
{
    const Vector2 Share = Map.GetShare(Place);

    return { (Share.m_X + 0.5f) * m_Size.m_X + Map.m_Offset.m_X, (Share.m_Y + 0.5f) * m_Size.m_Y + Map.m_Offset.m_Y };
}

void AreaPicture::Choose(int32_t Sign)
{
    const auto Mark = [](CompositionNode* pSign, const char* Choice, bool IsChosen)
    {
        if (pSign != nullptr)
        {
            pSign->PlayMarker(IsChosen ? "choice" : "show");
        }

        if (NodeBase* const pRing = pSign != nullptr ? pSign->Find(Choice) : nullptr)
        {
            pRing->SetVisible(IsChosen);
        }
    };

    Mark(m_pPlayer, "player_a_choice", Sign == MapSign_Player);
    Mark(m_pGoal, "target_choice", Sign == MapSign_Goal);
    Mark(m_pClient, "post_choice", Sign == MapSign_Client);
    Mark(m_pSavePoint, "save_choice", Sign == MapSign_SavePoint);

    for (CompositionNode* const pPort : m_Ports)
    {
        Mark(pPort, "port_choice", Sign == MapSign_Port);
    }

    for (CompositionNode* const pWell : m_Wells)
    {
        Mark(pWell, "well_choice", Sign == MapSign_Well);
    }

    for (size_t Kind = 0; Kind < m_Shops.size(); ++Kind)
    {
        const int32_t Picture = map_signs::GetPicture(static_cast<map_signs::Shop>(Kind));
        Mark(m_Shops[Kind], "shop_choice", Sign == MapSign_FirstShop + Picture - 1);
    }
}

/** @brief Two of the files have a name of their own for the layer: one with a blank in it, and one without a number (measured). */
CompositionNode* AreaPicture::FindNameLayer(const char* LayerPrefix, size_t Index) const
{
    static constexpr size_t kNameSize = 32;
    char Layer[kNameSize];
    snprintf(Layer, sizeof(Layer), "%s%02zu", LayerPrefix, Index + 1);

    CompositionNode* pLayer = m_pMap->FindComposition(Layer);

    if (pLayer == nullptr && Index == 0 && strcmp(LayerPrefix, "spot_txt_r_") == 0)
    {
        pLayer = m_pMap->FindComposition("spot_txt r_01");
        pLayer = pLayer == nullptr ? m_pMap->FindComposition("spot_txt_r") : pLayer;
    }

    return pLayer;
}

void AreaPicture::WriteNames(const char* LayerPrefix, const char* Composition, const AreaMap::Names& Texts)
{
    for (size_t Index = 0; Index < Texts.size(); ++Index)
    {
        CompositionNode* const pLayer = Texts[Index] != 0 ? FindNameLayer(LayerPrefix, Index) : nullptr;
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
        { "enemy_other_icon", 45, nullptr }, // as many as enemies (inferred: the file's place for them is the same)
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

/** @brief Who has something to say, and who has a quest to give, whose sign is brighter. The sign of their shop goes for it. */
void AreaPicture::ShowPerson(const CActorHumanNpc& Person, const Vector2& Place, int32_t Client)
{
    static constexpr int32_t kByButton = 0;

    const bool IsClient = Client >= 0 && ScriptActors::GetInstance().FindPerson(Client) == &Person;
    const bool HasFunction = !Person.GetTalkCallback(kByButton).m_Function.empty();
    const TalkRecord::Reach Reach = CTalkWindow::GetInstance().GetReach(Person.GetTalk(kByButton));
    const bool IsHeardFar = HasFunction || Reach == TalkRecord::Reach::Far;

    if (Person.GetShop() && (IsClient || IsHeardFar))
    {
        m_HiddenShops.set(static_cast<size_t>(*Person.GetShop()));
    }

    if (IsClient || (!IsHeardFar && Reach == TalkRecord::Reach::Near))
    {
        const CompositionNode* const pSign = AddSign(Sign::Person, Place);

        if (NodeBase* const pBright = pSign != nullptr ? pSign->Find("npc_icon_img") : nullptr)
        {
            pBright->SetVisible(IsClient);
        }

        if (NodeBase* const pGrey = pSign != nullptr ? pSign->Find("npc_other_icon_img") : nullptr)
        {
            pGrey->SetVisible(!IsClient);
        }
    }
    else if (IsHeardFar)
    {
        AddSign(Sign::Talker, Place);
    }
}

void AreaPicture::ShowPlaces(void) const
{
    const map_signs::Shops Shops = map_signs::FindShops() & ~m_HiddenShops;
    const bool HasPort = map_signs::HasPort();
    const bool HasSavePoint = m_Use == Use::Book ? map_signs::HasSavePointInBook(m_Number) : map_signs::HasSavePoint(m_Number);

    for (size_t Kind = 0; Kind < m_Shops.size(); ++Kind)
    {
        SetShown(m_Shops[Kind], Shops.test(Kind));
    }

    for (CompositionNode* const pPort : m_Ports)
    {
        SetShown(pPort, HasPort);
    }

    for (size_t Well = 0; Well < m_Wells.size(); ++Well)
    {
        SetShown(m_Wells[Well], map_signs::HasWell(Well));
    }

    SetShown(m_pSavePoint, HasSavePoint);
}

void AreaPicture::ShowSigns(const AreaMap& Map, const Vector2& Centre, const Vector2* pFrame)
{
    static constexpr float kBeyond = 25.0f; // so far outside of the frame a sign can still be seen a little

    const int32_t Client = map_signs::GetClient();
    m_HiddenShops.reset();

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

        const uint32_t ActorKind = pActor->GetKind();

        if (m_Use != Use::Small && ActorKind != CActor::Kind_Companion && ActorKind != CActor::Kind_Unknown10)
        {
            continue;
        }

        switch (ActorKind)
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

        case CActor::Kind_Unknown800:
            AddSign(Sign::Animal, Place);
            break;

        case CActor::Kind_Companion:
        case CActor::Kind_Unknown10:
            AddSign(Sign::Friend, Place);
            break;

        case CActor::Kind_Person:
            if (const auto* const pPerson = dynamic_cast<const CActorHumanNpc*>(pActor.get()))
            {
                ShowPerson(*pPerson, Place, Client);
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

    if (std::exchange(m_Number, Number) != Number && m_Pictures.size() > 1)
    {
        // The names and the ways of a floor go with its picture. 0x140440790 (read), where they glide.
        static constexpr const char* kFloors[] = { "show1", "show2", "show3" };
        m_pMap->PlayMarker(kFloors[std::clamp(Number - kFirstFloor, 0, static_cast<int32_t>(std::size(kFloors)) - 1)]);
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

    ShowPlaces();
}
