#include "game/HomePages.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/ButtonSigns.h"
#include "game/CAudioMan.h"
#include "game/CompanionMan.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/InputManager.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr size_t kNameSize = 32;

/** @brief The sounds of the pages, by the numbers of 0x1403CAA30. */
enum HomePageSound : uint32_t
{
    HomePageSound_Choose = 2,
    HomePageSound_Step = 4,
    HomePageSound_Back = 7,
    HomePageSound_Refused = 8,
    HomePageSound_NextList = 10,
};

static void PlaySe(HomePageSound Sound) { TaskSound::GetInstance().PlaySe(Sound); }

/** @brief A layer whose name has a number behind it, from 1 on. */
static NodeBase* FindNumbered(const CompositionNode& Owner, const char* Name, size_t Index)
{
    char Full[kNameSize];
    snprintf(Full, sizeof(Full), "%s_%02zu", Name, Index + 1);

    return Owner.Find(Full);
}

/** @brief A line between two buttons comes as if it was drawn; those that are there already stay. */
static void ShowLine(NodeBase* pLine, bool IsShown)
{
    if (pLine == nullptr || pLine->IsVisible() == IsShown)
    {
        return;
    }

    pLine->SetVisible(IsShown);

    if (auto* const pMoves = dynamic_cast<CompositionNode*>(pLine))
    {
        pMoves->PlayMarker("open", true);
    }
}

static bool IsPressed(uint8_t Bits) noexcept { return (Bits & BUTTON_PRESSED) != 0; }

// ---- A button --------------------------------------------------------------------------------------------------------------------

bool HomeRow::Create(const UiFont& Font, const tp::res::ResourcePack& Circles, const CompositionNode& Owner, const char* Layer,
                     const char* CircleLayer)
{
    m_pFont = &Font;
    m_pNode = Owner.FindComposition(Layer);
    m_bIsChosen = false;

    if (m_pNode == nullptr)
    {
        return false;
    }

    m_pNode->PlayMarker("normal");
    m_pCircle = menu_parts::Attach(*m_pNode, CircleLayer, Circles, { menu_parts::kCirclePackName, "circle.tanda", CircleLayer });

    if (m_pCircle != nullptr)
    {
        m_pCircle->PlayMarker("hide");
    }

    return true;
}

void HomeRow::SetTexts(const std::string& Text, const std::string& Shadow) const
{
    m_pFont->SetText(*m_pNode, "btn_txt", Text);
    m_pFont->SetText(*m_pNode, "btn_shadow_txt", Shadow);
}

void HomeRow::SetChosen(bool Value)
{
    if (std::exchange(m_bIsChosen, Value) != Value && m_pCircle != nullptr)
    {
        m_pCircle->PlayMarker(Value ? "open" : "close", true);
    }
}

bool HomeRow::IsUnder(const MenuInput& Input) const
{
    return m_pNode->IsVisible() && m_pNode->Contains({ Input.m_MouseX * kCanvasSize.m_X, Input.m_MouseY * kCanvasSize.m_Y });
}

// ---- Magic -----------------------------------------------------------------------------------------------------------------------

static constexpr int32_t kLastMagicOfAll = 12;

const HomeMagic& HomeMagic::Get(int32_t Number) noexcept
{
    static constexpr HomeMagic kMagics[] = {
        { 0, 10000400, 10015000, 30091400 },  { 1, 5000100, 10010800, 30091600 },  { 2, 5000200, 10010700, 30091500 },
        { 3, 5000300, 10010900, 30090600 },   { 4, 5000400, 10010600, 30090700 },  { 5, 5000500, 10010500, 30090800 },
        { 6, 5000600, 10010400, 30090900 },   { 7, 5000700, 10011100, 30091000 },  { 8, 5000800, 10011200, 30091100 },
        { 9, 5000900, 10011000, 30091200 },   { 10, 5001000, 10011300, 30091300 }, { 11, 30091700, 30092000, 30092200 },
        { 12, 30091800, 30091900, 30092100 },
    };

    static_assert(std::size(kMagics) == kLastMagicOfAll + 1);

    return kMagics[Number > 0 && Number <= kLastMagicOfAll ? Number : 0];
}

std::vector<int32_t> HomeMagic::FindAll(void)
{
    static constexpr int32_t kLastArt = 2;
    static constexpr int32_t kLastOfBook = 10;

    const GameProgress& Progress = GameProgress::GetInstance();
    const bool HasBook = Progress.GetData().m_bHasWhiteBook != 0;
    const bool IsKaine = Progress.GetData().m_bIsKaineStory == 1;
    std::vector<int32_t> Found;

    for (int32_t Number = 1; Number <= kLastMagicOfAll; ++Number)
    {
        const bool IsOffered = Number <= kLastArt || (Number <= kLastOfBook ? HasBook : IsKaine);

        if (IsOffered && Progress.HasMagic(Number))
        {
            Found.push_back(Number);
        }
    }

    Found.push_back(0);

    return Found;
}

HomeMagicTitle HomeMagicTitle::Get(void)
{
    static constexpr int32_t kKnowsMagicFlag = 519;

    const GameProgress& Progress = GameProgress::GetInstance();

    if (Progress.GetData().m_bIsKaineStory != 1)
    {
        return { 10000000, 10010000 };
    }

    return Progress.IsFlagOn(GameProgress::Set::Snow, kKnowsMagicFlag) ? HomeMagicTitle{ 30090200, 10010000 }
                                                                       : HomeMagicTitle{ 30090100, 30090400 };
}

static uint8_t GetPadLayout(void)
{
    const SystemSaveData* const pSystem = GameSaveDataManager::GetInstance().GetSystemData();

    return pSystem != nullptr ? pSystem->m_PadLayout : uint8_t(0);
}

bool HomeMagicPage::CanChange(int32_t Slot, uint8_t PadLayout) noexcept
{
    static constexpr uint8_t kLastOfLeftHand = 3;
    static constexpr uint8_t kLastOfOneHand = 6;

    const bool IsOnRight = Slot % kSides != 0;
    const bool HasLeftOnly = PadLayout >= 1 && PadLayout <= kLastOfLeftHand;
    const bool HasRightOnly = PadLayout > kLastOfLeftHand && PadLayout <= kLastOfOneHand;

    return IsOnRight ? !HasLeftOnly : !HasRightOnly;
}

int32_t HomeMagicPage::FindNext(int32_t Slot, const MenuInput& Input) noexcept
{
    if (IsPressed(Input.GetUp()))
    {
        return Slot % kSides + kSides;
    }

    if (IsPressed(Input.GetDown()))
    {
        return Slot % kSides;
    }

    if (IsPressed(Input.GetLeft()))
    {
        return Slot - Slot % kSides;
    }

    return IsPressed(Input.GetRight()) ? Slot - Slot % kSides + 1 : Slot;
}

bool HomeMagicPage::CreateSide(Side& Which, const char* Layer, const char* const (&LineNames)[2], const tp::res::ResourcePack& Circles)
{
    static constexpr menu_parts::Part kArrows[] = { menu_parts::kArrowUp, menu_parts::kArrowDown };
    static constexpr const char* kArrowLayers[] = { "arrow_outline_up", "arrow_outline_down" };

    Which.m_pNode = m_pAll->FindComposition(Layer);
    CompositionNode* const pList = Which.m_pNode != nullptr ? Which.m_pNode->FindComposition("skill_btn_list") : nullptr;

    if (pList == nullptr)
    {
        return false;
    }

    pList->PlayMarker("init_position");
    BookTools::SetShown(*pList, "skill_btn_10", false); // only seen while retail's list glides
    BookTools::SetShown(*Which.m_pNode, "skill_circle_list", false);

    for (size_t Row = 0; Row < Which.m_Rows.size(); ++Row)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "skill_btn_%02zu", Row + 1);

        if (!Which.m_Rows[Row].Create(*m_pTools->m_pFont, Circles, *pList, Name, "circle_s"))
        {
            return false;
        }

        for (size_t Set = 0; Set < std::size(LineNames); ++Set)
        {
            Which.m_Lines[Set][Row] = FindNumbered(*Which.m_pNode, LineNames[Set], Row);
            ShowLine(Which.m_Lines[Set][Row], false);
        }
    }

    for (size_t Index = 0; Index < std::size(kArrows); ++Index)
    {
        if (m_pTools->m_pArrow != nullptr)
        {
            menu_parts::Attach(*Which.m_pNode, kArrowLayers[Index], *m_pTools->m_pArrow, kArrows[Index]);
        }

        Which.m_Arrows[Index] = Which.m_pNode->FindComposition(kArrowLayers[Index]);
    }

    return true;
}

bool HomeMagicPage::Create(const BookTools& Tools, const tp::res::ResourcePack& Circles, CompositionNode& All)
{
    // In the order of the slots: below on the left, below on the right, above on the left, above on the right.
    static constexpr const char* kButtons[] = { "key_btn_02", "key_btn_03", "key_btn_01", "key_btn_04" };
    static constexpr const char* kLines[] = { "key_line_02", "key_line_04", "key_line_01", "key_line_03" };
    static constexpr const char* kSigns[] = { "key_img_l2", "key_img_r2", "key_img_l1", "key_img_r1" };
    static constexpr const char* kLeftLines[] = { "l2_line", "l1_line" };
    static constexpr const char* kRightLines[] = { "r2_line", "r1_line" };

    m_pTools = &Tools;
    m_pAll = &All;
    m_bIsInList = false;
    const CompositionNode* const pMenu = All.FindComposition("skill_menu");

    if (pMenu == nullptr)
    {
        return false;
    }

    BookTools::SetShown(*pMenu, "title_txt", false); // 0x1404D9720 (read)

    for (size_t Slot = 0; Slot < m_Slots.size(); ++Slot)
    {
        if (!m_Slots[Slot].Create(*Tools.m_pFont, Circles, *pMenu, kButtons[Slot], "circle_s"))
        {
            return false;
        }

        m_SlotLines[Slot] = pMenu->Find(kLines[Slot]);
        m_Signs[Slot] = pMenu->FindComposition(kSigns[Slot]);
        ShowLine(m_SlotLines[Slot], false);

        if (m_Signs[Slot] != nullptr)
        {
            m_Signs[Slot]->PlayMarker("normal");
        }
    }

    return CreateSide(m_Sides[0], "skill_l_menu", kLeftLines, Circles) && CreateSide(m_Sides[1], "skill_r_menu", kRightLines, Circles);
}

void HomeMagicPage::Open(void)
{
    m_Magics = HomeMagic::FindAll();
    m_bIsInList = false;
    m_Slot = CanChange(0, GetPadLayout()) ? 0 : 1;

    for (int32_t Slot = 0; Slot < kSlots; ++Slot)
    {
        m_Slots[static_cast<size_t>(Slot)].SetChosen(Slot == m_Slot);
        ShowLine(m_SlotLines[static_cast<size_t>(Slot)], Slot == m_Slot);
    }

    WriteSlots();
    WriteSigns();
    m_pAll->PlayMarker("skill_open", true);
}

/** @brief 0x1404A8230 and 0x1404A8110 (read). */
void HomeMagicPage::WriteSlots(void) const
{
    static constexpr int32_t kNothingText = 10000500;
    static constexpr int32_t kNothingShadow = 10015100;

    for (int32_t Slot = 0; Slot < kSlots; ++Slot)
    {
        const int32_t Number = GameProgress::GetInstance().GetMagicSlot(Slot);
        const HomeMagic& Magic = HomeMagic::Get(Number);
        const HomeRow& Row = m_Slots[static_cast<size_t>(Slot)];
        const bool HasMagic = std::ranges::find(m_Magics, Number) != m_Magics.end() && Number != 0;

        Row.SetTexts(m_pTools->GetText(HasMagic ? Magic.m_NameText : kNothingText),
                     m_pTools->GetText(HasMagic ? Magic.m_ShadowText : kNothingShadow));
        Row.Play(CanChange(Slot, GetPadLayout()) ? "normal" : "disabled");
    }
}

/** @brief The buttons of the pad, or the keys, by whichever was used last. 0x1404DDFA0 (read). */
void HomeMagicPage::WriteSigns(void)
{
    static constexpr size_t kFirstMagicAction = 4; // of the settings' actions

    const ButtonSigns& Signs = ButtonSigns::GetInstance();
    const bool IsPad = InputManager::GetInstance().IsPadInUse();
    m_Revision = Signs.GetRevision();

    for (size_t Slot = 0; Slot < m_Signs.size(); ++Slot)
    {
        if (m_Signs[Slot] == nullptr)
        {
            continue;
        }

        std::string Text;
        ButtonSigns::Append(Text, Signs.GetSignOfAction(kFirstMagicAction + Slot));
        m_pTools->m_pFont->SetText(*m_Signs[Slot], "key_icon", IsPad ? Text : std::string());
        m_pTools->m_pFont->SetText(*m_Signs[Slot], "keyboard_icon", IsPad ? std::string() : Text);
    }
}

/**
 * @brief While a list is open the other buttons are faint. 0x1404DD940 (read).
 *
 * DELIBERATE DEVIATION: retail takes the signs beside them in another order than the buttons, so that with two of the four the sign of the
 * open button gets faint and that of another one does not.
 */
void HomeMagicPage::Dim(bool IsDimmed) const
{
    for (int32_t Slot = 0; Slot < kSlots; ++Slot)
    {
        const auto Index = static_cast<size_t>(Slot);

        if (Slot == m_Slot)
        {
            continue;
        }

        if (IsDimmed || CanChange(Slot, GetPadLayout()))
        {
            m_Slots[Index].Play(IsDimmed ? "unselected_in" : "normal");
        }

        if (m_Signs[Index] != nullptr)
        {
            m_Signs[Index]->PlayMarker(IsDimmed ? "unselected_in" : "unselected_out", true);
        }
    }
}

HomePageResult HomeMagicPage::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_Revision != ButtonSigns::GetInstance().GetRevision())
    {
        WriteSigns();
    }

    if (!m_bIsInList)
    {
        return UpdateSlots(Input);
    }

    UpdateList(Input, DeltaSeconds);

    return HomePageResult::Stays;
}

void HomeMagicPage::MoveTo(int32_t Slot)
{
    if (Slot == m_Slot)
    {
        return;
    }

    m_Slots[static_cast<size_t>(m_Slot)].SetChosen(false);
    ShowLine(m_SlotLines[static_cast<size_t>(m_Slot)], false);
    m_Slot = Slot;
    m_Slots[static_cast<size_t>(m_Slot)].SetChosen(true);
    ShowLine(m_SlotLines[static_cast<size_t>(m_Slot)], true);
    PlaySe(HomePageSound_Step);
}

HomePageResult HomeMagicPage::UpdateSlots(const MenuInput& Input)
{
    const bool IsLeft = m_Slot % kSides == 0;
    const bool IsOutwards = IsPressed(IsLeft ? Input.GetLeft() : Input.GetRight()); // from the button on to its list
    bool IsChosen = Input.IsDecidePressed() || (Input.m_bIsActive && IsOutwards);

    MoveTo(FindNext(m_Slot, Input));

    for (int32_t Slot = 0; Slot < kSlots; ++Slot)
    {
        const bool IsUnder = Input.m_bHasMouseMoved && m_Slots[static_cast<size_t>(Slot)].IsUnder(Input);

        // The button itself, on the pad or the keyboard, is the shortest way to it.
        if (IsUnder || IsPressed(Input.m_Magic[static_cast<size_t>(Slot)]))
        {
            MoveTo(Slot);
            IsChosen = IsChosen || !IsUnder || Input.IsClicked();
        }
    }

    if (IsChosen)
    {
        if (CanChange(m_Slot, GetPadLayout()))
        {
            OpenList();
        }
        else
        {
            PlaySe(HomePageSound_Refused);
        }
    }
    else if (Input.IsCancelPressed())
    {
        PlaySe(HomePageSound_Back);
        return HomePageResult::Back;
    }

    return HomePageResult::Stays;
}

// ---- The list beside a button ----------------------------------------------------------------------------------------------------

void HomeMagicPage::OpenList(void)
{
    const auto Found = std::ranges::find(m_Magics, GameProgress::GetInstance().GetMagicSlot(m_Slot));
    m_Cursor = Found != m_Magics.end() ? static_cast<int32_t>(Found - m_Magics.begin()) : 0;
    m_First = BookList::FindFirst(0, m_Cursor, kRowsSeen, static_cast<int32_t>(m_Magics.size()));
    m_bIsInList = true;
    m_Steps.Reset();
    Dim(true);
    WriteList();
    m_pAll->PlayMarker(m_Slot % kSides == 0 ? "skill_l_open" : "skill_r_open", true);
    PlaySe(HomePageSound_NextList);
}

void HomeMagicPage::CloseList(void)
{
    m_bIsInList = false;
    Dim(false);
    m_pAll->PlayMarker(m_Slot % kSides == 0 ? "skill_l_close" : "skill_r_close", true);
}

void HomeMagicPage::ShowLines(void) const
{
    const Side& Shown = m_Sides[static_cast<size_t>(m_Slot % kSides)];

    for (size_t Set = 0; Set < Shown.m_Lines.size(); ++Set)
    {
        for (size_t Row = 0; Row < Shown.m_Lines[Set].size(); ++Row)
        {
            const bool IsHere = static_cast<int32_t>(Set) == m_Slot / kSides && static_cast<int32_t>(Row) == m_Cursor - m_First;
            ShowLine(Shown.m_Lines[Set][Row], IsHere);
        }
    }
}

void HomeMagicPage::WriteList(void)
{
    Side& Shown = GetSide();
    const auto Count = static_cast<int32_t>(m_Magics.size());

    for (int32_t Row = 0; Row < kRowsSeen; ++Row)
    {
        HomeRow& Place = Shown.m_Rows[static_cast<size_t>(Row)];
        const bool HasRow = m_First + Row < Count;
        Place.SetVisible(HasRow);
        Place.SetChosen(HasRow && m_First + Row == m_Cursor);

        if (HasRow)
        {
            const HomeMagic& Magic = HomeMagic::Get(m_Magics[static_cast<size_t>(m_First + Row)]);
            Place.SetTexts(m_pTools->GetText(Magic.m_NameText), m_pTools->GetText(Magic.m_ShadowText));
        }
    }

    const bool HasMore[] = { m_First > 0, m_First + kRowsSeen < Count };

    for (size_t Index = 0; Index < std::size(HasMore); ++Index)
    {
        if (Shown.m_Arrows[Index] != nullptr)
        {
            Shown.m_Arrows[Index]->SetVisible(HasMore[Index]);
        }
    }

    if (const CompositionNode* const pHelp = m_pAll->FindComposition("explanation"))
    {
        m_pTools->SetText(*pHelp, "explanation_txt", HomeMagic::Get(m_Magics[static_cast<size_t>(m_Cursor)]).m_HelpText);
    }

    ShowLines();
}

void HomeMagicPage::UpdateList(const MenuInput& Input, float DeltaSeconds)
{
    const auto Count = static_cast<int32_t>(m_Magics.size());
    int32_t Wanted = m_Cursor + m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    Wanted = Wanted < 0 ? Count - 1 : Wanted >= Count ? 0 : Wanted;
    bool IsChosen = Input.IsDecidePressed();

    if (Input.m_Wheel != 0)
    {
        Wanted = std::clamp(m_Cursor + (Input.m_Wheel > 0 ? -1 : 1), 0, Count - 1);
    }

    for (int32_t Row = 0; Input.m_bHasMouseMoved && Input.m_Wheel == 0 && Row < kRowsSeen; ++Row)
    {
        if (GetSide().m_Rows[static_cast<size_t>(Row)].IsUnder(Input))
        {
            Wanted = m_First + Row;
            IsChosen = IsChosen || Input.IsClicked();
        }
    }

    if (Wanted != std::exchange(m_Cursor, Wanted))
    {
        m_First = BookList::FindFirst(m_First, m_Cursor, kRowsSeen, Count);
        WriteList();
        PlaySe(HomePageSound_Step);
    }

    if (IsChosen)
    {
        GameProgress::GetInstance().SetMagicSlot(m_Slot, m_Magics[static_cast<size_t>(m_Cursor)]);
        CloseList();
        WriteSlots();
        PlaySe(HomePageSound_Choose);

        return;
    }

    const bool IsInwards = Input.m_bIsActive && IsPressed(m_Slot % kSides == 0 ? Input.GetRight() : Input.GetLeft());

    if (Input.IsCancelPressed() || IsInwards)
    {
        CloseList();
        PlaySe(Input.IsCancelPressed() ? HomePageSound_Back : HomePageSound_NextList);
    }
}

// ---- Orders ----------------------------------------------------------------------------------------------------------------------

/** @brief Somebody who can be ordered: their name, and what they can be told. Every text has its shadow. */
struct OrderTexts
{
    int32_t m_Name;
    int32_t m_NameShadow;
    int32_t m_FirstOrder; // the others are a hundred further each
    int32_t m_FirstOrderShadow;
};

static constexpr OrderTexts kOrderTexts[] = {
    { 9030000, 10022000, 9040000, 10022400 },
    { 9030300, 10022300, 9020000, 10021700 },
    { 9030100, 10022100, 9000000, 10021100 },
    { 9030200, 10022200, 9010000, 10021400 },
};

static const OrderTexts& GetTexts(HomeOrdersPage::Who Which) noexcept { return kOrderTexts[static_cast<size_t>(Which)]; }

/** @brief The place of a companion's way to fight in the save. Slot 364 of their classes. */
static int32_t& GetFightingStyle(HomeOrdersPage::Who Which) noexcept
{
    return GameProgress::GetInstance().GetData().m_FightingStyles[Which == HomeOrdersPage::Who::Kaine ? 1 : 2];
}

/** @brief 0x1404D7E40 (read). Not built: the soldiers of a place in the story. */
std::vector<HomeOrdersPage::Who> HomeOrdersPage::FindAll(void)
{
    using Companion = CompanionMan::Who;

    const auto IsThere = [](Companion Which)
    {
        const CActorPartner* const pActor = CompanionMan::GetInstance().Find(Which);

        return pActor != nullptr && CompanionMan::GetInstance().IsPresent(Which) && !pActor->IsLedByScript();
    };

    std::vector<Who> Found = { Who::Animal }; // retail leaves it out in one place, a map that is not built

    if (IsThere(Companion::Kaine))
    {
        Found.push_back(Who::Kaine);
    }

    if (IsThere(Companion::Emil))
    {
        Found.push_back(Who::Emil);
    }

    return Found;
}

bool HomeOrdersPage::Create(const BookTools& Tools, const tp::res::ResourcePack& Circles, CompositionNode& All)
{
    m_pTools = &Tools;
    m_pAll = &All;
    m_bIsInOrders = false;
    const CompositionNode* const pPeople = All.FindComposition("cmd_act_menu");
    const CompositionNode* const pOrders = All.FindComposition("cmd_menu");

    if (pPeople == nullptr || pOrders == nullptr)
    {
        return false;
    }

    char Name[kNameSize];

    for (size_t Person = 0; Person < kMostPeople; ++Person)
    {
        snprintf(Name, sizeof(Name), "order_btn_%02zu", Person + 1);

        if (!m_PeopleRows[Person].Create(*Tools.m_pFont, Circles, *pPeople, Name, "circle_m"))
        {
            return false;
        }

        m_PeopleLines[Person] = FindNumbered(*pPeople, "order_line", Person);
        ShowLine(m_PeopleLines[Person], false);

        for (size_t Order = 0; Order < kMostOrders; ++Order)
        {
            snprintf(Name, sizeof(Name), "order_line_%02zu", Person + 1);
            m_OrderLines[Person][Order] = FindNumbered(*pOrders, Name, Order);
            ShowLine(m_OrderLines[Person][Order], false);
        }
    }

    for (size_t Order = 0; Order < kMostOrders; ++Order)
    {
        snprintf(Name, sizeof(Name), "order_btn_%02zu", Order + 1);

        if (!m_OrderRows[Order].Create(*Tools.m_pFont, Circles, *pOrders, Name, "circle_l"))
        {
            return false;
        }

        m_Checks[Order] = Tools.m_pCheck != nullptr
                              ? menu_parts::Attach(*m_OrderRows[Order].GetNode(), "check_icon", *Tools.m_pCheck, menu_parts::kCheck)
                              : nullptr;
    }

    return true;
}

void HomeOrdersPage::Open(void)
{
    m_People = FindAll();
    m_Person = 0;
    m_bIsInOrders = false;
    m_Steps.Reset();

    for (size_t Person = 0; Person < kMostPeople; ++Person)
    {
        HomeRow& Row = m_PeopleRows[Person];
        Row.SetVisible(Person < m_People.size());
        Row.SetChosen(Person == m_Person);
        Row.Play("normal");

        if (Person < m_People.size())
        {
            const OrderTexts& Texts = GetTexts(m_People[Person]);
            Row.SetTexts(m_pTools->GetText(Texts.m_Name), m_pTools->GetText(Texts.m_NameShadow));
        }
    }

    ShowLines();
    m_pAll->PlayMarker("cmd_act_open", true);
}

void HomeOrdersPage::ShowLines(void) const
{
    for (size_t Person = 0; Person < kMostPeople; ++Person)
    {
        ShowLine(m_PeopleLines[Person], Person == m_Person);

        for (size_t Order = 0; Order < kMostOrders; ++Order)
        {
            ShowLine(m_OrderLines[Person][Order], m_bIsInOrders && Person == m_Person && Order == m_Order);
        }
    }
}

template <size_t Count>
bool HomeOrdersPage::Move(std::array<HomeRow, Count>& Rows, size_t Used, size_t& Cursor, const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    size_t Wanted = (Cursor + Used + static_cast<size_t>(Step + static_cast<int32_t>(Used))) % Used;
    bool IsChosen = Input.IsDecidePressed();

    for (size_t Row = 0; Input.m_bHasMouseMoved && Row < Used; ++Row)
    {
        if (Rows[Row].IsUnder(Input))
        {
            Wanted = Row;
            IsChosen = IsChosen || Input.IsClicked();
        }
    }

    if (Wanted != Cursor)
    {
        Rows[Cursor].SetChosen(false);
        Rows[Wanted].SetChosen(true);
        Cursor = Wanted;
        ShowLines();
        PlaySe(HomePageSound_Step);
    }

    return IsChosen;
}

HomePageResult HomeOrdersPage::Update(const MenuInput& Input, float DeltaSeconds)
{
    return m_bIsInOrders ? UpdateOrders(Input, DeltaSeconds) : UpdatePeople(Input, DeltaSeconds);
}

HomePageResult HomeOrdersPage::UpdatePeople(const MenuInput& Input, float DeltaSeconds)
{
    if (Move(m_PeopleRows, m_People.size(), m_Person, Input, DeltaSeconds) || Input.IsRightPressed())
    {
        OpenOrders();
    }
    else if (Input.IsCancelPressed() || Input.IsLeftPressed())
    {
        PlaySe(Input.IsCancelPressed() ? HomePageSound_Back : HomePageSound_NextList);
        m_pAll->PlayMarker("cmd_act_close", true);

        return HomePageResult::Back;
    }

    return HomePageResult::Stays;
}

/** @brief 0x1404D6360 (read): the mark begins at the order that is in force. */
void HomeOrdersPage::OpenOrders(void)
{
    static constexpr int32_t kNextText = 100;

    const Who Which = GetWho();
    const OrderTexts& Texts = GetTexts(Which);
    const bool IsCompanion = Which == Who::Kaine || Which == Who::Emil;
    const int32_t Now = IsCompanion ? GetFightingStyle(Which) : -1;
    m_Order = Now > 0 && Now < static_cast<int32_t>(kMostOrders) ? static_cast<size_t>(Now) : 0;
    m_bIsInOrders = true;
    m_Steps.Reset();

    for (size_t Order = 0; Order < kMostOrders; ++Order)
    {
        const int32_t Further = static_cast<int32_t>(Order) * kNextText;
        HomeRow& Row = m_OrderRows[Order];
        Row.SetVisible(Order < GetOrderCount());
        Row.SetChosen(Order == m_Order);
        Row.Play("normal");

        if (Order < GetOrderCount())
        {
            Row.SetTexts(m_pTools->GetText(Texts.m_FirstOrder + Further), m_pTools->GetText(Texts.m_FirstOrderShadow + Further));
        }

        if (m_Checks[Order] != nullptr)
        {
            m_Checks[Order]->SetVisible(static_cast<int32_t>(Order) == Now);
            m_Checks[Order]->PlayMarker("show");
        }
    }

    for (size_t Person = 0; Person < m_People.size(); ++Person)
    {
        m_PeopleRows[Person].Play(Person == m_Person ? "normal" : "unselected_in");
    }

    ShowLines();
    m_pAll->PlayMarker("cmd_open", true);
    PlaySe(HomePageSound_NextList);
}

HomePageResult HomeOrdersPage::UpdateOrders(const MenuInput& Input, float DeltaSeconds)
{
    if (Move(m_OrderRows, GetOrderCount(), m_Order, Input, DeltaSeconds))
    {
        Give();
        return HomePageResult::Closes;
    }

    if (Input.IsCancelPressed() || Input.IsLeftPressed())
    {
        PlaySe(Input.IsCancelPressed() ? HomePageSound_Back : HomePageSound_NextList);
        m_bIsInOrders = false;

        for (size_t Person = 0; Person < m_People.size(); ++Person)
        {
            if (Person != m_Person)
            {
                m_PeopleRows[Person].Play("unselected_out");
            }
        }

        ShowLines();
        m_pAll->PlayMarker("cmd_sel_close", true);
    }

    return HomePageResult::Stays;
}

/** @brief 0x1404D6030 (read): the companion remembers it, and the player calls it out. */
void HomeOrdersPage::Give(void) const
{
    /** @brief The numbers of the lines for the three orders, for the player before and after the years between. */
    static constexpr int32_t kLines[][2][kMostOrders] = {
        { { 40, 10, 50 }, { 40, 10, 50 } },
        { { 80, 90, 100 }, { 110, 80, 70 } },
    };

    const Who Which = GetWho();

    if (Which == Who::Animal)
    {
        capgras::NotBuilt(0x1406B56E0, "calling an animal that somebody can ride on");
        return;
    }

    GetFightingStyle(Which) = static_cast<int32_t>(m_Order);

    const size_t Half = GameProgress::GetInstance().IsSecondHalf() ? 1 : 0;
    const int32_t Line = kLines[Which == Who::Kaine ? 0 : 1][Half][m_Order];
    char Name[kNameSize * 2];
    snprintf(Name, sizeof(Name), "RA_EXID_ORDER_NIER0%d0_%05d", static_cast<int>(Half) + 1, Line);
    CAudioMan::GetInstance().PlayVoice(Name);
    capgras::Log("an order for the companion %d: %zu", static_cast<int>(Which), m_Order);
}
