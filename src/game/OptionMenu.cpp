#include "game/OptionMenu.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"

using Kind = OptionSettingItemListParam::Kind;

/** @brief The windows, by their numbers. */
enum OptionWindow : uint32_t
{
    OptionWindow_Title = 2260,
    OptionWindow_Defaults = 2262,
    OptionWindow_SaveChanges = 2263,
    OptionWindow_Leave = 2264,
    OptionWindow_AutoBattle = 2270,
    OptionWindow_OnlyWhenEasy = 2271,
    OptionWindow_OtherLanguage = 2716,
};

/** @brief The names of the rows that lead somewhere, in nier_text.txd. */
enum RowName : int32_t
{
    RowName_Settings = 6720000,
    RowName_Difficulty = 6720400,
    RowName_Clothes = 6720500,
    RowName_Greeting = 30080400,
    RowName_Licence = 1500500,
    RowName_Credits = 1504200,
    RowName_Return = 6731000,
    RowName_Easy = 6760000,
    RowName_Normal = 6760100,
    RowName_Hard = 6760200,
};

/** @brief The rows of the page of the others. */
enum Other : int32_t
{
    Other_AllDefaults = 0,
    Other_Load = 1,
    Other_Title = 2,
    Other_Quit = 3,
};

OptionMenuRootSequence::OptionMenuRootSequence(OptionView& View, bool IsFromHome, const OptionProgress& Progress)
    : m_View(View), m_bIsFromHome(IsFromHome), m_Progress(Progress), m_Copy(std::make_unique<SystemSaveData>(View.GetSettings())),
      m_NewPlayer(std::make_unique<SystemSaveData>())
{
    // The language of a new player is that of Windows in retail (0x1403B3460, read); here the one that is there stays.
    m_NewPlayer->Reset(m_Copy->m_TextLanguage);
}

/** @brief 0x140490140 (read). */
void OptionMenuRootSequence::Start(void)
{
    m_State = State::Chooses;

    if (m_bIsFromHome)
    {
        ShowList(false, OptionPage::Settings, 0);
        return;
    }

    ShowList(true, OptionPage::Settings, 0);
    m_View.PlaySe(OptionSound::Open);
}

// ---- The lists -------------------------------------------------------------------------------------------------------------------

void OptionMenuRootSequence::ShowList(bool IsFirst, OptionPage Page, int32_t Chosen)
{
    m_bIsFirst = IsFirst;
    m_Page = Page;
    m_Rows.clear();

    for (const OptionSettingItemListParam::Item& Item :
         m_View.GetList(IsFirst ? GetFirstOptionListName(m_Progress) : GetOptionListName(Page, m_Progress)))
    {
        OptionRow Row;
        Row.m_Kind = Item.m_Kind;
        Row.m_NameText = Item.m_NameText;
        Row.m_HelpText = Item.m_HelpText;
        Row.m_bIsIndented = Item.m_IsIndented != 0;
        Row.m_pField = FindOptionField(Item.m_NameText);
        m_Rows.push_back(Row);
    }

    if (!IsFirst && Page == OptionPage::Game)
    {
        AddFriendlyFire();
    }

    uint32_t UsableBits = 0;

    for (size_t Row = 0; Row < m_Rows.size(); ++Row)
    {
        UsableBits |= m_Rows[Row].m_Kind != Kind::Space ? 1u << Row : 0u;
    }

    m_Selection.Reset(static_cast<int32_t>(m_Rows.size()), ButtonSelectionController::Orientation::Vertical, Chosen);
    m_Selection.SetLimits(UsableBits, true);
    m_FirstRow = 0;
    Scroll();
    Refresh();
}

/** @brief Ours: a row that the game's list does not have, below the last of its settings. It says nothing about itself, on purpose. */
void OptionMenuRootSequence::AddFriendlyFire(void)
{
    const auto Last = std::ranges::find_if(m_Rows.rbegin(), m_Rows.rend(), [](const OptionRow& Row) { return Row.m_pField != nullptr; });

    if (Last == m_Rows.rend())
    {
        return;
    }

    OptionRow Row;
    Row.m_Kind = Kind::Value;
    Row.m_NameText = OptionText_FriendlyFire;
    Row.m_pField = FindOptionField(OptionText_FriendlyFire);
    m_Rows.insert(Last.base(), Row);
}

/** @brief Of the page of the others: loading and the way to the title are for the home. 0x1404944A0 (read) says it for every page. */
bool OptionMenuRootSequence::IsUsable(size_t Row) const noexcept
{
    const bool IsForHomeOnly = m_Page == OptionPage::Others && (Row == Other_Load || Row == Other_Title);

    return !IsForHomeOnly || m_bIsFromHome;
}

/** @brief 0x140496170 and 0x1404947E0 (read), and 0x140499490 (read) for the first list, which says how difficult the game is. */
void OptionMenuRootSequence::Refresh(void)
{
    static constexpr int32_t kLevels[] = { RowName_Easy, RowName_Normal, RowName_Hard };

    for (size_t Index = 0; Index < m_Rows.size(); ++Index)
    {
        OptionRow& Row = m_Rows[Index];
        Row.m_bIsUsable = m_bIsFirst || IsUsable(Index);

        if (m_bIsFirst && Row.m_NameText == RowName_Difficulty)
        {
            const uint32_t Level = m_View.GetSettings().m_Difficulty;
            Row.m_Value = Level < std::size(kLevels) ? kLevels[Level] : -1;
        }

        if (m_Page == OptionPage::Difficulty && !m_bIsFirst)
        {
            const auto Level = std::ranges::find(kLevels, Row.m_NameText);
            Row.m_bIsMarked = Level != std::end(kLevels) && Level - std::begin(kLevels) == static_cast<ptrdiff_t>(m_Copy->m_Difficulty);
        }

        if (Row.m_pField == nullptr || Row.m_Kind == Kind::Button)
        {
            continue;
        }

        const OptionField& Field = *Row.m_pField;
        const int32_t Place = FindOptionValue(*m_Copy, Field);
        Row.m_Value = Place >= 0 ? Field.m_Values[static_cast<size_t>(Place)].m_Text : GetOption(*m_Copy, Field);
        Row.m_bCanGoLeft = CanChangeOption(*m_Copy, Field, true, m_bIsFromHome);
        Row.m_bCanGoRight = CanChangeOption(*m_Copy, Field, false, m_bIsFromHome);
        Row.m_bIsUsable = Row.m_bCanGoLeft || Row.m_bCanGoRight;
    }

    OptionView::Page Shown;
    Shown.m_bIsFirst = m_bIsFirst;
    Shown.m_Which = m_Page;
    Shown.m_Rows = m_Rows;
    Shown.m_FirstRow = m_FirstRow;
    Shown.m_Chosen = m_Selection.GetSelection();
    m_View.ShowPage(Shown);
}

/** @brief The window moves only as far as the cursor needs it to. 0x14048D610 (read). */
void OptionMenuRootSequence::Scroll(void) noexcept
{
    const int32_t Chosen = m_Selection.GetSelection();
    m_FirstRow = std::clamp(m_FirstRow, std::max(Chosen - kShownRows + 1, 0), std::max(Chosen, 0));
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void OptionMenuRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_State == State::Closes)
    {
        m_State = m_View.IsGone() ? State::Gone : State::Closes;
        return;
    }

    if (m_State == State::Gone || m_View.IsWindowOpen())
    {
        return;
    }

    if (m_Question != Question::None)
    {
        Answer();
        return;
    }

    if (m_Rows.empty())
    {
        return;
    }

    const int32_t Before = m_Selection.GetSelection();
    const int32_t Shown = Input.m_bHasMouseMoved ? m_View.FindRowAt(Input.m_MouseX, Input.m_MouseY) : -1;
    const int32_t Hovered = Shown >= 0 && m_FirstRow + Shown < static_cast<int32_t>(m_Rows.size()) ? m_FirstRow + Shown : -1;
    m_Selection.Update(Input, Hovered, DeltaSeconds);

    if (m_Selection.GetSelection() != Before)
    {
        m_View.PlaySe(OptionSound::Cursor);
        Scroll();
        Refresh();
    }

    // A click on a value is one on an arrow, a click on a button decides.
    const OptionRow& Row = m_Rows[static_cast<size_t>(m_Selection.GetSelection())];
    const bool HasValue = Row.m_pField != nullptr && Row.m_Kind != Kind::Button;
    const bool IsHit = Input.IsClicked() && m_View.FindRowAt(Input.m_MouseX, Input.m_MouseY) == m_Selection.GetSelection() - m_FirstRow;
    const OptionArrow Arrow = IsHit && HasValue ? m_View.FindArrowAt(Input.m_MouseX, Input.m_MouseY) : OptionArrow::None;

    if (HasValue && (Input.IsLeftPressed() || Arrow == OptionArrow::Left))
    {
        Change(true);
    }
    else if (HasValue && (Input.IsRightPressed() || Arrow == OptionArrow::Right))
    {
        Change(false);
    }
    else if (!HasValue && (Input.IsDecidePressed() || IsHit))
    {
        Decide();
    }
    else if (Input.IsCancelPressed())
    {
        Cancel();
    }
}

/** @brief 0x140498410 (read). */
void OptionMenuRootSequence::Change(bool IsLeft)
{
    const OptionField& Field = *m_Rows[static_cast<size_t>(m_Selection.GetSelection())].m_pField;

    if (!CanChangeOption(*m_Copy, Field, IsLeft, m_bIsFromHome))
    {
        return;
    }

    ChangeOption(*m_Copy, Field, IsLeft);

    if (m_Page == OptionPage::Sound)
    {
        m_View.PreviewVolumes(*m_Copy);
    }

    m_View.PlaySe(OptionSound::Change);
    Refresh();
}

// ---- Deciding --------------------------------------------------------------------------------------------------------------------

/** @brief 0x140493570 (read), and 0x140492670 for the list of the pages. */
void OptionMenuRootSequence::Decide(void)
{
    const int32_t Row = m_Selection.GetSelection();
    const int32_t NameText = m_Rows[static_cast<size_t>(Row)].m_NameText;

    if (m_bIsFirst)
    {
        DecideFirst(NameText);
        return;
    }

    if (NameText == OptionText_Defaults)
    {
        m_View.PlaySe(OptionSound::Decide);
        Ask(OptionWindow_Defaults, Question::Defaults);
        return;
    }

    if (NameText == OptionText_Apply)
    {
        m_View.PlaySe(OptionSound::Decide);

        if (!IsChanged())
        {
            return;
        }

        if (m_Copy->m_TextLanguage != m_View.GetSettings().m_TextLanguage)
        {
            Ask(OptionWindow_OtherLanguage, Question::OtherLanguage);
            return;
        }

        Store();
        return;
    }

    switch (m_Page)
    {
    case OptionPage::Settings:
        if (static_cast<OptionPage>(Row + 1) == OptionPage::AutoBattle && m_View.GetSettings().m_Difficulty != 0)
        {
            m_View.OpenWindow(OptionWindow_OnlyWhenEasy);
            return;
        }

        m_ChosenPage = Row;
        m_View.PlaySe(OptionSound::Decide);
        ShowList(false, static_cast<OptionPage>(Row + 1), 0);
        break;

    case OptionPage::Others:
        DecideOthers(Row);
        break;

    case OptionPage::Difficulty:
        DecideDifficulty(NameText);
        break;

    default:
        capgras::Log("the options have nothing behind this row yet: text %d", NameText);
        m_View.PlaySe(OptionSound::Refused);
        break;
    }
}

/** @brief 0x140498A80 (read). */
void OptionMenuRootSequence::DecideFirst(int32_t NameText)
{
    m_ChosenFirst = m_Selection.GetSelection();

    switch (NameText)
    {
    case RowName_Settings:
        m_View.PlaySe(OptionSound::TurnPage);
        m_View.PlaySe(OptionSound::Decide);
        ShowList(false, OptionPage::Settings, 0);
        break;

    case RowName_Difficulty:
        m_View.PlaySe(OptionSound::TurnPage);
        m_View.PlaySe(OptionSound::Decide);
        ShowList(false, OptionPage::Difficulty, static_cast<int32_t>(m_Copy->m_Difficulty));
        break;

    case RowName_Return:
        m_View.PlaySe(OptionSound::Decide);
        Finish(Result::None);
        break;

    default:
        capgras::Log("the options have nothing behind this row yet: text %d", NameText);
        m_View.PlaySe(OptionSound::Refused);
        break;
    }
}

void OptionMenuRootSequence::DecideDifficulty(int32_t NameText)
{
    if (NameText == RowName_Return)
    {
        m_View.PlaySe(OptionSound::Decide);

        if (IsChanged())
        {
            Ask(OptionWindow_SaveChanges, Question::SaveChanges);
            return;
        }

        GoBack();
        return;
    }

    m_Copy->m_Difficulty = static_cast<uint32_t>(m_Selection.GetSelection());
    m_View.PlaySe(OptionSound::Decide);
    Refresh();
}

void OptionMenuRootSequence::DecideOthers(int32_t Row)
{
    if (!IsUsable(static_cast<size_t>(Row)))
    {
        m_View.PlaySe(OptionSound::Refused);
        return;
    }

    m_View.PlaySe(OptionSound::Decide);

    switch (Row)
    {
    case Other_AllDefaults:
        Ask(OptionWindow_Defaults, Question::AllDefaults);
        break;
    case Other_Load:
        Ask(OptionWindow_Leave, Question::Load);
        break;
    case Other_Title:
        Ask(OptionWindow_Title, Question::Title);
        break;
    case Other_Quit:
        Ask(OptionWindow_Leave, Question::Quit);
        break;
    default:
        break;
    }
}

/** @brief The end of 0x140498410 and of 0x140498140 (read). */
void OptionMenuRootSequence::Cancel(void)
{
    m_View.PlaySe(OptionSound::Back);

    if (m_bIsFirst || (m_Page == OptionPage::Settings && m_bIsFromHome))
    {
        Finish(Result::None);
        return;
    }

    if (IsChanged())
    {
        Ask(OptionWindow_SaveChanges, Question::SaveChanges);
        return;
    }

    GoBack();
}

void OptionMenuRootSequence::GoBack(void)
{
    const bool IsOfFirstList = m_Page == OptionPage::Settings || m_Page >= OptionPage::Difficulty || m_bCameFromDifficulty;

    if (IsOfFirstList && !m_bIsFromHome)
    {
        m_bCameFromDifficulty = false;
        m_View.PlaySe(OptionSound::TurnPage);
        ShowList(true, OptionPage::Settings, m_ChosenFirst);
        return;
    }

    ShowList(false, OptionPage::Settings, m_ChosenPage);
}

// ---- Questions -------------------------------------------------------------------------------------------------------------------

void OptionMenuRootSequence::Ask(uint32_t Window, Question About)
{
    m_Question = About;
    m_View.OpenWindow(Window);
}

/** @brief 0x140499560 (read), once the window is closed. */
void OptionMenuRootSequence::Answer(void)
{
    const Question About = m_Question;
    const bool IsYes = m_View.HasSaidYes();
    m_Question = Question::None;

    if (About == Question::GoBack)
    {
        // Who has chosen the easiest game is asked whether it shall fight by itself.
        if (m_Page == OptionPage::Difficulty && m_Copy->m_Difficulty == 0)
        {
            Ask(OptionWindow_AutoBattle, Question::AutoBattle);
            return;
        }

        GoBack();
        return;
    }

    if (!IsYes)
    {
        if (About == Question::SaveChanges)
        {
            *m_Copy = m_View.GetSettings();
            m_View.PreviewVolumes(*m_Copy);
            GoBack();
        }

        return; // also after the question about automatic fighting: the page stays
    }

    switch (About)
    {
    case Question::SaveChanges:
        if (m_Copy->m_TextLanguage != m_View.GetSettings().m_TextLanguage)
        {
            Ask(OptionWindow_OtherLanguage, Question::OtherLanguageAndBack);
            return;
        }

        Store();
        m_Question = Question::GoBack;
        break;

    case Question::OtherLanguage:
        Store();
        break;

    case Question::OtherLanguageAndBack:
        Store();
        m_Question = Question::GoBack;
        break;

    case Question::Defaults:
    case Question::AllDefaults:
        Reset();
        break;

    case Question::AutoBattle:
        m_bCameFromDifficulty = true;
        m_Copy->m_HasAutoBattle = 1;
        ShowList(false, OptionPage::AutoBattle, 0);
        break;

    case Question::Load:
        Finish(Result::Load);
        break;

    case Question::Title:
        Finish(Result::Title);
        break;

    case Question::Quit:
        Finish(Result::Quit);
        break;

    default:
        break;
    }
}

/** @brief The pages that "restore all defaults" is about. 0x140499560 (read). */
bool OptionMenuRootSequence::IsPageOfAll(OptionPage Page) const noexcept
{
    const bool IsAutoBattle = Page == OptionPage::AutoBattle;

    return Page > OptionPage::Settings && Page < OptionPage::Difficulty && Page != OptionPage::Language && Page != OptionPage::Screen &&
           (!IsAutoBattle || m_View.GetSettings().m_Difficulty == 0);
}

bool OptionMenuRootSequence::IsChanged(void) const noexcept
{
    const SystemSaveData& Now = m_View.GetSettings();

    if (m_Page != OptionPage::Others)
    {
        return IsOptionPageChanged(m_Page, *m_Copy, Now);
    }

    bool IsAnyChanged = false;

    for (int32_t Page = 0; Page < static_cast<int32_t>(OptionPage::Count); ++Page)
    {
        IsAnyChanged |= IsPageOfAll(static_cast<OptionPage>(Page)) && IsOptionPageChanged(static_cast<OptionPage>(Page), *m_Copy, Now);
    }

    return IsAnyChanged;
}

void OptionMenuRootSequence::Store(void)
{
    auto New = std::make_unique<SystemSaveData>(m_View.GetSettings());

    for (int32_t Page = 0; Page < static_cast<int32_t>(OptionPage::Count); ++Page)
    {
        const auto Which = static_cast<OptionPage>(Page);

        if (Which == m_Page || (m_Page == OptionPage::Others && IsPageOfAll(Which)))
        {
            CopyOptionPage(Which, *m_Copy, *New);
        }
    }

    m_View.Store(*New);
    *m_Copy = *New;
    Refresh();
}

void OptionMenuRootSequence::Reset(void)
{
    const uint8_t WeaponSwitch = m_Copy->m_AutoBattle[AutoBattle_WeaponSwitch];

    for (int32_t Page = 0; Page < static_cast<int32_t>(OptionPage::Count); ++Page)
    {
        const auto Which = static_cast<OptionPage>(Page);

        if (Which == m_Page || (m_Page == OptionPage::Others && IsPageOfAll(Which)))
        {
            ResetOptionPage(Which, *m_NewPlayer, *m_Copy, m_bIsFromHome);
        }
    }

    // What is not in the list yet stays as it was.
    if (!m_Progress.m_bHasWeaponKinds)
    {
        m_Copy->m_AutoBattle[AutoBattle_WeaponSwitch] = WeaponSwitch;
    }

    m_View.PreviewVolumes(*m_Copy);
    Refresh();
}

void OptionMenuRootSequence::Finish(Result Next)
{
    m_Result = Next;
    m_State = State::Closes;
    m_View.PlaySe(OptionSound::Close);
    m_View.Close();
}
