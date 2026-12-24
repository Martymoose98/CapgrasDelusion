#include "game/ShopMenu.h"

#include <algorithm>

#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/WeaponMan.h"

static constexpr int32_t kLeaveButton = 2;
static constexpr int32_t kYes = 0;

/** @brief A price times the shop's rate, without what is behind the point. The small number is retail's. In 0x1400CFCC0 (read). */
static int32_t GetPrice(int32_t Price, float Rate) noexcept
{
    static constexpr float kAgainstRounding = 0.0000001f;

    return static_cast<int32_t>(static_cast<float>(Price) * (Rate + kAgainstRounding));
}

/** @brief The bits of the buttons that go to the left, to the right, up and down. */
static uint32_t GetLeft(const MenuInput& Input) noexcept
{
    return Input.m_PadLeft | Input.m_StickLeft | Input.m_KeyLeft | Input.m_KeyWalkLeft;
}

static uint32_t GetRight(const MenuInput& Input) noexcept
{
    return Input.m_PadRight | Input.m_StickRight | Input.m_KeyRight | Input.m_KeyWalkRight;
}

static uint32_t GetUp(const MenuInput& Input) noexcept
{
    return Input.m_PadUp | Input.m_StickUp | Input.m_KeyUp | Input.m_KeyForward;
}

static uint32_t GetDown(const MenuInput& Input) noexcept
{
    return Input.m_PadDown | Input.m_StickDown | Input.m_KeyDown | Input.m_KeyBack;
}

// ---- What there is ---------------------------------------------------------------------------------------------------------------

std::vector<ShopRow> ShopMenuRootSequence::MakeRowsToBuy(const ShopRegister::Shop& Shop)
{
    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<ShopRow> Rows;

    for (const ShopRegister::Item& Offer : Shop.m_Items)
    {
        const std::optional<ItemRecord> Record = WeaponMan::GetInstance().FindThing(Offer.m_Item);

        if (!Record)
        {
            continue;
        }

        const int32_t Weapon = WeaponMan::GetWeaponOfItem(Offer.m_Item);
        const bool IsSingle = (Record->m_Flags & ItemRecord::Flag_Single) != 0;
        const bool HasWeapon = Weapon >= 0 && Progress.GetData().m_WeaponLevels[Weapon] >= 0;
        const int32_t Owned = Weapon >= 0 ? static_cast<int32_t>(HasWeapon) : Progress.GetItemCount(Offer.m_Item);

        if (IsSingle && Owned > 0)
        {
            continue;
        }

        const int32_t Most = IsSingle ? 1 : std::max(Record->GetMostCount() - Owned, 0);
        Rows.push_back({ Offer.m_Item, GetPrice(Record->m_BuyPrice, Offer.m_PriceRate), Owned, Most });
    }

    return Rows;
}

std::vector<ShopRow> ShopMenuRootSequence::MakeRowsToSell(const ShopRegister::Shop& Shop)
{
    static constexpr uint32_t kFlagsForSale = 0x4F; // all but documents and keys

    std::vector<ShopRow> Rows;

    for (const ItemRecord& Record : CItemDatabase::GetInstance().GetRecords())
    {
        const int32_t Owned = GameProgress::GetInstance().GetItemCount(Record.m_Number);

        if (Owned <= 0 || Record.m_SellPrice < 0 || (Record.m_Flags & kFlagsForSale) == 0)
        {
            continue;
        }

        const auto Offer = std::ranges::find(Shop.m_Items, Record.m_Number, &ShopRegister::Item::m_Item);
        const float Rate = Offer != Shop.m_Items.end() ? Offer->m_PriceRate : 1.0f;
        Rows.push_back({ Record.m_Number, GetPrice(Record.m_SellPrice, Rate), Owned, Owned });
    }

    return Rows;
}

std::vector<ShopRow> ShopMenuRootSequence::MakeRowsToForge(void)
{
    static constexpr int32_t kLastLevel = static_cast<int32_t>(snow::WeaponSpec::kLevels) - 1;

    // Two weapons of the additional story, which only these two flags of the game bring into the list.
    static constexpr int32_t kLateWeapons[] = { 29, 50 };
    static constexpr int32_t kLateFlags[] = { 556, 918 };

    const GameProgress& Progress = GameProgress::GetInstance();
    const bool HasLate = std::ranges::any_of(kLateFlags, [&Progress](int32_t Flag)
                                             { return Progress.IsFlagOn(GameProgress::Set::Game, Flag); });
    std::vector<ShopRow> Rows;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        const int32_t Level = Progress.GetData().m_WeaponLevels[Weapon];
        const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);
        const bool IsLate = std::ranges::find(kLateWeapons, Weapon) != std::end(kLateWeapons);

        if (pSpec == nullptr || Level < 0 || Level >= kLastLevel || (IsLate && !HasLate))
        {
            continue;
        }

        const int32_t Item = WeaponMan::kFirstItem + Level * WeaponMan::kItemsPerLevel + Weapon;
        Rows.push_back({ Item, pSpec->m_Upgrades[Level].m_Price, Level, 0 });
    }

    return Rows;
}

bool ShopMenuRootSequence::CanForge(const ShopRow& Row)
{
    static constexpr uint32_t kMaterialFlag = 0x08;

    const GameProgress& Progress = GameProgress::GetInstance();
    const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(WeaponMan::GetWeaponOfItem(Row.m_Item));

    if (pSpec == nullptr || Row.m_Price > Progress.GetData().m_Money)
    {
        return false;
    }

    int32_t Needs = 0;

    for (const snow::WeaponUpgrade::Need& Need : pSpec->m_Upgrades[Row.m_Owned].m_Needs)
    {
        if (Need.m_Item < 0)
        {
            continue;
        }

        const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Need.m_Item);

        if (pRecord == nullptr || (pRecord->m_Flags & kMaterialFlag) == 0 || Progress.GetItemCount(Need.m_Item) < Need.m_Count)
        {
            return false;
        }

        ++Needs;
    }

    return Needs > 0;
}

std::vector<ShopRow> ShopMenuRootSequence::MakeRows(void) const
{
    switch (m_Mode)
    {
    case ShopMode::Buy:
        return MakeRowsToBuy(m_Shop);
    case ShopMode::Sell:
        return MakeRowsToSell(m_Shop);
    default:
        return MakeRowsToForge();
    }
}

int32_t ShopMenuRootSequence::GetSum(void) const noexcept
{
    int32_t Sum = 0;

    for (const ShopRow& Row : m_Rows)
    {
        Sum += Row.m_Price * Row.m_Count;
    }

    return Sum;
}

// ---- The three buttons -----------------------------------------------------------------------------------------------------------

void ShopMenuRootSequence::Start(const ShopRegister::Shop& Shop)
{
    m_Shop = Shop;
    m_State = State::Opens;
    m_Rows.clear();
    m_Button = 0;
    m_Wait = 0.0f;
    m_Steps.Reset();
    m_Counts.Reset();
    m_bHasForged = false;
    m_View.Open(Shop.m_Title, Shop.m_Kind == ShopRegister::Kind::Weapons);
    m_View.ShowButtons(m_Button);
}

void ShopMenuRootSequence::Leave(void)
{
    // The better weapon is in the player's hand from now on. In 0x1400CEA30 (read).
    if (m_bHasForged)
    {
        WeaponMan::GetInstance().Choose(WeaponMan::GetChosen());
    }

    m_View.PlaySe(ShopSound::Back); // which sound it has here was not read
    m_View.ShowButtons(std::nullopt);
    m_View.Close();
    m_State = State::Closes;
}

void ShopMenuRootSequence::UpdateButtons(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Step = m_Steps.FindStep(GetLeft(Input), GetRight(Input), DeltaSeconds);
    const int32_t Pointed = m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY);
    const bool MakesWeapons = m_Shop.m_Kind == ShopRegister::Kind::Weapons;
    int32_t Wanted = (m_Button + Step + ShopMenuView::kButtons) % ShopMenuView::kButtons;

    // The place in the middle is empty where weapons are made better.
    if (MakesWeapons && Wanted != 0 && Wanted != kLeaveButton)
    {
        Wanted += Step;
    }

    Wanted = Input.m_bHasMouseMoved && Pointed >= 0 ? Pointed : Wanted;

    if (Wanted != m_Button)
    {
        m_Button = Wanted;
        m_View.PlaySe(ShopSound::Step);
        m_View.ShowButtons(m_Button);
    }

    const bool IsDecided = Input.IsDecidePressed() || (Input.IsClicked() && Pointed == m_Button);

    if (Input.IsCancelPressed() || (IsDecided && m_Button == kLeaveButton))
    {
        Leave();
    }
    else if (IsDecided)
    {
        Choose(MakesWeapons ? ShopMode::Forge : static_cast<ShopMode>(m_Button));
    }
}

void ShopMenuRootSequence::Choose(ShopMode Mode)
{
    static constexpr float kWaitSeconds = 0.28f; // 0x3E8F5C29

    m_Mode = Mode;
    m_Rows = MakeRows();
    m_First = 0;
    m_Cursor = 0;
    m_Wait = kWaitSeconds;
    m_State = State::Lists;
    m_Steps.Reset();
    m_Counts.Reset();
    m_View.PlaySe(ShopSound::Choose);
    m_View.ShowButtons(std::nullopt);
    m_View.OpenList(Mode);
    ShowRows();
}

// ---- The list --------------------------------------------------------------------------------------------------------------------

void ShopMenuRootSequence::ShowRows(void)
{
    const int32_t Cost = m_Rows.empty() ? 0 : m_Rows[static_cast<size_t>(m_Cursor)].m_Price;
    m_View.ShowRows(m_Mode, m_Rows, m_First, m_Cursor, m_Mode == ShopMode::Forge ? Cost : GetSum());
}

void ShopMenuRootSequence::Move(int32_t Cursor)
{
    const auto Count = static_cast<int32_t>(m_Rows.size());
    m_Cursor = (Cursor + Count) % Count;
    m_First = std::clamp(m_First, std::max(m_Cursor - ShopMenuView::kRows + 1, 0), m_Cursor);
    m_View.PlaySe(ShopSound::Step);
    ShowRows();
}

int32_t ShopMenuRootSequence::GetMostNow(void) const noexcept
{
    const ShopRow& Row = m_Rows[static_cast<size_t>(m_Cursor)];

    if (m_Mode == ShopMode::Sell || Row.m_Price <= 0)
    {
        return Row.m_Most;
    }

    const int32_t ForOthers = GetSum() - Row.m_Price * Row.m_Count;
    const int32_t Left = std::max(GameProgress::GetInstance().GetData().m_Money - ForOthers, 0);

    return std::min(Row.m_Most, Left / Row.m_Price);
}

bool ShopMenuRootSequence::ChangeCount(int32_t Step)
{
    ShopRow& Row = m_Rows[static_cast<size_t>(m_Cursor)];
    const int32_t Most = GetMostNow();
    const int32_t Before = Row.m_Count;
    const int32_t Wanted = Before + Step;
    Row.m_Count = Wanted < 0 ? Most : Wanted > Most ? 0 : Wanted;

    return Row.m_Count != Before;
}

void ShopMenuRootSequence::UpdateList(const MenuInput& Input, float DeltaSeconds)
{
    if (Input.IsCancelPressed())
    {
        m_View.PlaySe(ShopSound::Back);
        m_View.CloseList();
        m_View.ShowButtons(m_Button);
        m_State = State::Selects;

        return;
    }

    if (m_Rows.empty())
    {
        return;
    }

    const int32_t Place = Input.m_bHasMouseMoved ? m_View.FindPlaceAt(Input.m_MouseX, Input.m_MouseY) : -1;
    const bool IsOnRow = Place >= 0 && m_First + Place < static_cast<int32_t>(m_Rows.size());

    // The smith's list has no count and no button for the mouse, so there a click on the marked row is enough (inferred).
    const int32_t Clicked = Input.IsClicked() ? m_View.FindCountArrowAt(Input.m_MouseX, Input.m_MouseY) : 0;
    const bool IsRowClicked =
        m_Mode == ShopMode::Forge && Input.IsClicked() && m_First + m_View.FindPlaceAt(Input.m_MouseX, Input.m_MouseY) == m_Cursor;

    if (const int32_t Step = m_Steps.FindStep(GetUp(Input), GetDown(Input), DeltaSeconds); Step != 0 && m_Rows.size() > 1)
    {
        Move(m_Cursor + Step);
    }
    else if (IsOnRow && m_First + Place != m_Cursor)
    {
        Move(m_First + Place);
    }
    else if (const int32_t More = m_Counts.FindStep(GetLeft(Input), GetRight(Input), DeltaSeconds) + Clicked;
             More != 0 && m_Mode != ShopMode::Forge)
    {
        m_View.PlaySe(ChangeCount(More) ? ShopSound::Count : ShopSound::Refused);
        ShowRows();
    }
    else if (Input.IsDecidePressed() || IsRowClicked || (Input.IsClicked() && m_View.IsConfirmAt(Input.m_MouseX, Input.m_MouseY)))
    {
        const bool HasChosen = m_Mode == ShopMode::Forge
                                   ? CanForge(m_Rows[static_cast<size_t>(m_Cursor)])
                                   : std::ranges::any_of(m_Rows, [](const ShopRow& Row) { return Row.m_Count > 0; });
        m_View.PlaySe(HasChosen ? ShopSound::Choose : ShopSound::Refused);

        if (!HasChosen && m_Mode == ShopMode::Forge)
        {
            m_View.ShowRefusal();
        }

        if (HasChosen)
        {
            m_Answer = kYes;
            m_State = State::Asks;
            m_Steps.Reset();
            m_View.ShowQuestion(m_Mode, m_Answer);
        }
    }
}

// ---- The question ----------------------------------------------------------------------------------------------------------------

void ShopMenuRootSequence::Trade(void)
{
    GameProgress& Progress = GameProgress::GetInstance();
    const int32_t Sign = m_Mode == ShopMode::Buy ? 1 : -1;
    Progress.AddMoney(-Sign * GetSum());

    for (const ShopRow& Row : m_Rows)
    {
        if (Row.m_Count == 0)
        {
            continue;
        }

        if (const int32_t Weapon = WeaponMan::GetWeaponOfItem(Row.m_Item); Weapon >= 0)
        {
            Progress.GetData().m_WeaponLevels[Weapon] = static_cast<int8_t>(WeaponMan::GetLevelOfItem(Row.m_Item));
        }
        else
        {
            Progress.SetItemCount(Row.m_Item, Progress.GetItemCount(Row.m_Item) + Sign * Row.m_Count);
        }
    }

    // DELIBERATE DIFFERENCE: retail's list stays as it was until it is opened again, also with what is sold out by now.
    m_Rows = MakeRows();
    m_Cursor = std::clamp(m_Cursor, 0, std::max(static_cast<int32_t>(m_Rows.size()) - 1, 0));
    m_First = std::clamp(m_First, std::max(m_Cursor - ShopMenuView::kRows + 1, 0), m_Cursor);
    m_View.PlaySe(ShopSound::Money);
}

void ShopMenuRootSequence::Forge(void)
{
    GameProgress& Progress = GameProgress::GetInstance();
    const ShopRow Chosen = m_Rows[static_cast<size_t>(m_Cursor)];
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Chosen.m_Item);
    const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);
    m_View.PlaySe(ShopSound::Money);

    if (pSpec == nullptr)
    {
        return;
    }

    for (const snow::WeaponUpgrade::Need& Need : pSpec->m_Upgrades[Chosen.m_Owned].m_Needs)
    {
        if (Need.m_Item >= 0)
        {
            Progress.SetItemCount(Need.m_Item, Progress.GetItemCount(Need.m_Item) - Need.m_Count);
        }
    }

    Progress.AddMoney(-Chosen.m_Price);
    ++Progress.GetData().m_WeaponLevels[Weapon];
    m_bHasForged = true;
    m_Rows = MakeRows();
    m_Cursor = std::clamp(m_Cursor, 0, std::max(static_cast<int32_t>(m_Rows.size()) - 1, 0));
    m_First = std::clamp(m_First, std::max(m_Cursor - ShopMenuView::kRows + 1, 0), m_Cursor);
    m_View.ShowForged(Chosen.m_Item, Chosen.m_Owned + 1);
}

void ShopMenuRootSequence::LeaveQuestion(void)
{
    for (ShopRow& Row : m_Rows)
    {
        Row.m_Count = 0;
    }

    m_State = State::Lists;
    m_Steps.Reset();
    m_View.ShowQuestion(m_Mode, std::nullopt);
    ShowRows();
}

void ShopMenuRootSequence::UpdateQuestion(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Step = m_Steps.FindStep(GetLeft(Input), GetRight(Input), DeltaSeconds);
    const int32_t Pointed = m_View.FindAnswerAt(Input.m_MouseX, Input.m_MouseY);
    int32_t Wanted = (m_Answer + Step + ShopMenuView::kAnswers) % ShopMenuView::kAnswers;
    Wanted = Input.m_bHasMouseMoved && Pointed >= 0 ? Pointed : Wanted;

    if (Wanted != m_Answer)
    {
        m_Answer = Wanted;
        m_View.PlaySe(ShopSound::Step);
        m_View.ShowQuestion(m_Mode, m_Answer);
    }

    const bool IsDecided = Input.IsDecidePressed() || (Input.IsClicked() && Pointed == m_Answer);

    if (IsDecided && m_Answer == kYes)
    {
        m_Mode == ShopMode::Forge ? Forge() : Trade();
        LeaveQuestion();
        m_State = m_Mode == ShopMode::Forge ? State::Tells : State::Lists;
    }
    else if (IsDecided || Input.IsCancelPressed())
    {
        m_View.PlaySe(ShopSound::Back);
        LeaveQuestion();
    }
}

void ShopMenuRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_Wait > 0.0f)
    {
        m_Wait -= DeltaSeconds;
        return;
    }

    switch (m_State)
    {
    case State::Opens:
        m_State = m_View.IsOpened() ? State::Selects : State::Opens;
        break;

    case State::Selects:
        UpdateButtons(Input, DeltaSeconds);
        break;

    case State::Lists:
        UpdateList(Input, DeltaSeconds);
        break;

    case State::Asks:
        UpdateQuestion(Input, DeltaSeconds);
        break;

    case State::Tells:
        m_State = m_View.IsForgedShown() ? State::Tells : State::Lists;
        break;

    case State::Closes:
        m_State = m_View.IsGone() ? State::Gone : State::Closes;
        break;

    case State::Gone:
        break;
    }
}
