#include "game/OptionOverlay.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "game/InputBindings.h"
#include "game/OptionMenu.h"
#include "libtp/hid/Keyboard.h"

/** @brief The windows, by their numbers. */
enum OverlayWindow : uint32_t
{
    OverlayWindow_Defaults = 2262,
    OverlayWindow_SaveChanges = 2263,
    OverlayWindow_ButtonTwice = 2281,
    OverlayWindow_HasGaps = 2291,
    OverlayWindow_KeyRefused = 2296,
    OverlayWindow_IsTaken = 2297,
    OverlayWindow_NoMenuButton = 2298,
    OverlayWindow_GoOn = 2299,
    OverlayWindow_SaveLayout = 2300,
};

static constexpr int32_t kLayoutCount = 7;
static constexpr uint8_t kOwnLayout = 7;
static constexpr uint8_t kNoButton = 0xFF;
static constexpr uint8_t kButtonCount = 0x14; // what is not below it is no button

/** @brief The button that is pressed on an arrow, or with a key: 0x140078090 and 0x140078270 with the hit of the pointer (read). */
static OptionArrow FindDirection(const OptionView& View, const MenuInput& Input)
{
    if (Input.IsLeftPressed())
    {
        return OptionArrow::Left;
    }

    if (Input.IsRightPressed())
    {
        return OptionArrow::Right;
    }

    return Input.IsClicked() ? View.FindArrowAt(Input.m_MouseX, Input.m_MouseY) : OptionArrow::None;
}

// ---- Brightness ------------------------------------------------------------------------------------------------------------------

OptionBrightness::OptionBrightness(OptionView& View, SystemSaveData& Copy) : m_View(View), m_Copy(Copy)
{
    m_View.ShowBrightness(Copy.m_Brightness);
}

OptionOverlay::Result OptionBrightness::Update(const MenuInput& Input, float)
{
    static constexpr int32_t kMost = 10;

    const OptionArrow Arrow = FindDirection(m_View, Input);

    if (Arrow != OptionArrow::None)
    {
        const int32_t Next = std::clamp(m_Copy.m_Brightness + (Arrow == OptionArrow::Left ? -1 : 1), 0, kMost);

        if (std::exchange(m_Copy.m_Brightness, Next) != Next)
        {
            m_View.PlaySe(OptionSound::Change);
            m_View.PreviewBrightness(Next);
            m_View.ShowBrightness(Next);
        }

        return Result::Open;
    }

    if (Input.IsDecidePressed())
    {
        m_View.PlaySe(OptionSound::Decide);
        m_View.ShowBrightness(std::nullopt);

        return Result::Closed;
    }

    if (Input.IsCancelPressed())
    {
        m_Copy.m_Brightness = m_View.GetSettings().m_Brightness;
        m_View.PlaySe(OptionSound::Back);
        m_View.PreviewBrightness(m_Copy.m_Brightness);
        m_View.ShowBrightness(std::nullopt);

        return Result::Closed;
    }

    return Result::Open;
}

// ---- The small list --------------------------------------------------------------------------------------------------------------

void OptionDialog::Open(OptionView& View, std::vector<OptionDialogRow> Rows, int32_t Chosen)
{
    m_Rows = std::move(Rows);
    m_FirstRow = std::max(Chosen - kShownRows + 1, 0);
    m_Selection.Reset(static_cast<int32_t>(m_Rows.size()), ButtonSelectionController::Orientation::Vertical, Chosen);
    View.ShowDialog(m_Rows, m_FirstRow, Chosen);
}

bool OptionDialog::Update(OptionView& View, const MenuInput& Input, float DeltaSeconds)
{
    const auto FindRow = [&]
    {
        const int32_t Shown = View.FindDialogRowAt(Input.m_MouseX, Input.m_MouseY);
        return Shown >= 0 && m_FirstRow + Shown < static_cast<int32_t>(m_Rows.size()) ? m_FirstRow + Shown : -1;
    };

    const int32_t Before = m_Selection.GetSelection();
    m_Selection.Update(Input, Input.m_bHasMouseMoved ? FindRow() : -1, DeltaSeconds);
    const int32_t Now = m_Selection.GetSelection();

    if (Now != Before)
    {
        m_FirstRow = std::clamp(m_FirstRow, std::max(Now - kShownRows + 1, 0), Now);
        View.PlaySe(OptionSound::Cursor);
        View.ShowDialog(m_Rows, m_FirstRow, Now);
    }

    return Input.IsDecidePressed() || (Input.IsClicked() && FindRow() == Now);
}

void OptionDialog::Close(OptionView& View)
{
    m_Rows.clear();
    View.ShowDialog({}, 0, -1);
}

// ---- The size of the window ------------------------------------------------------------------------------------------------------

OptionWindowSizes::OptionWindowSizes(OptionView& View, SystemSaveData& Copy) : m_View(View), m_Copy(Copy)
{
    const OptionWindowSize Now = { Copy.m_WindowWidth, Copy.m_WindowHeight };
    std::vector<OptionDialogRow> Rows;
    int32_t Chosen = 0;

    for (const OptionWindowSize& Size : View.GetWindowSizes())
    {
        Chosen = Size == Now ? static_cast<int32_t>(Rows.size()) : Chosen;
        Rows.push_back({ -1, Size, Size == Now, false });
    }

    if (!Rows.empty())
    {
        m_Dialog.Open(View, std::move(Rows), Chosen);
    }
}

OptionOverlay::Result OptionWindowSizes::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (!m_Dialog.IsOpen())
    {
        return Result::Closed;
    }

    if (m_Dialog.Update(m_View, Input, DeltaSeconds))
    {
        const OptionWindowSize Size = m_Dialog.GetRows()[static_cast<size_t>(m_Dialog.GetChosen())].m_Size;
        m_Copy.m_WindowWidth = Size.m_Width;
        m_Copy.m_WindowHeight = Size.m_Height;
        m_View.PlaySe(OptionSound::Decide);
        m_Dialog.Close(m_View);

        return Result::Closed;
    }

    if (Input.IsCancelPressed())
    {
        m_View.PlaySe(OptionSound::Back);
        m_Dialog.Close(m_View);

        return Result::Closed;
    }

    return Result::Open;
}

// ---- The pad ---------------------------------------------------------------------------------------------------------------------

/** @brief What can be done, in the order of the settings, by the names in nier_text.txd: the player's story of 0x1403D39B0 (read). */
static constexpr int32_t kActionNames[] = { 30077500, 30077400, 30077200, 30077300, 30076500, 30076700, 30076400, 30076600,
                                            30077600, 30077700, 30076800, 30077000, 30077100, 30076900, 30077800 };

static_assert(std::size(kActionNames) == InputBindings::kActions);

/** @brief Ours, behind the game's: changing over to Kaine. The settings have it in a place of its own. */
static constexpr size_t kSwitchAction = InputBindings::kActions;

static int32_t GetActionName(size_t Action) noexcept { return Action == kSwitchAction ? OptionText_PlayKaine : kActionNames[Action]; }

/** @brief The buttons of the pad's pages in their places. 0x140487C50 (read). */
static constexpr int32_t kPadButtons[OptionPadPage::kColumns][OptionPadPage::kRows] = { { 0, 1, 3, 2, 14, 12, 10 },
                                                                                       { 9, 8, -1, -1, -1, -1, -1 },
                                                                                       { 11, 4, 6, 7, 5, 15, 13 } };

/** @brief The columns of the page and the rows that are not for a button. */
enum PadColumn : int32_t
{
    PadColumn_Left,
    PadColumn_Middle,
    PadColumn_Right,
};

static constexpr int32_t kApplyRow = 2;   // of the middle one
static constexpr int32_t kDefaultRow = 0; // of the right one
static constexpr int32_t kApplyText = 30050900;
static constexpr int32_t kDefaultText = 30051300;

int32_t GetPadLayoutName(int32_t Layout) noexcept
{
    static constexpr int32_t kNames[kLayoutCount] = { 30075000, 30075100, 1506700, 1506800, 30075200, 1506900, 1507000 };

    return Layout >= 0 && Layout < kLayoutCount ? kNames[Layout] : -1;
}

/** @brief The button that changes over to Kaine, or none: the usual one gives way to an action of the game's, as in InputBindings. */
static uint8_t GetSwitchButton(uint8_t Stored, const uint8_t (&Buttons)[InputBindings::kActions]) noexcept
{
    const uint8_t Button = InputBindings::ReadSwitchButton(Stored);

    return Stored == 0 && std::ranges::find(Buttons, Button) != std::end(Buttons) ? kNoButton : Button;
}

/** @brief The button of an action, the one for Kaine included. */
static uint8_t GetButton(const SystemSaveData& Settings, size_t Action) noexcept
{
    return Action == kSwitchAction ? GetSwitchButton(Settings.m_SwitchButton, Settings.m_ActionButtons) : Settings.m_ActionButtons[Action];
}

/** @brief Fills in what every button of the page is for. @param Switch the button for Kaine */
static void FillPadPage(OptionPadPage& Page, const uint8_t (&Buttons)[InputBindings::kActions], uint8_t Switch)
{
    for (size_t Column = 0; Column < OptionPadPage::kColumns; ++Column)
    {
        for (size_t Row = 0; Row < OptionPadPage::kRows; ++Row)
        {
            const int32_t Button = kPadButtons[Column][Row];
            const auto Found = std::ranges::find(Buttons, static_cast<uint8_t>(Button));
            const bool IsUsed = Button >= 0 && Found != std::end(Buttons);

            const bool IsSwitch = Button >= 0 && Button == Switch;

            Page.m_Columns[Column][Row] = { Button,
                                            IsUsed     ? kActionNames[Found - std::begin(Buttons)]
                                            : IsSwitch ? static_cast<int32_t>(OptionText_PlayKaine)
                                                       : -1,
                                            Button >= 0 };
        }
    }
}

OptionPadLayouts::OptionPadLayouts(OptionView& View, SystemSaveData& Copy, int32_t Layout) : m_View(View), m_Copy(Copy), m_Layout(Layout)
{
    Show();
}

/** @brief The buttons above the triggers are only for a hand that holds that side. 0x140487C50 (read). */
void OptionPadLayouts::Show(void)
{
    static constexpr int32_t kLastOfLeftHand = 3;
    static constexpr size_t kLeftTrigger = 5;
    static constexpr size_t kLeftShoulder = 6;
    static constexpr size_t kRightShoulder = 0;
    static constexpr size_t kRightTrigger = 6;

    const bool HasLeftOnly = m_Layout > 0 && m_Layout <= kLastOfLeftHand;
    const bool HasRightOnly = m_Layout > kLastOfLeftHand;

    uint8_t Buttons[InputBindings::kActions];
    std::ranges::copy(m_View.GetPadLayout(m_Layout), std::begin(Buttons));

    OptionPadPage Page;
    Page.m_Layout = m_Layout;
    FillPadPage(Page, Buttons, GetSwitchButton(0, Buttons)); // a button of the player's own belongs to the own layout
    Page.m_Columns[PadColumn_Left][kLeftTrigger].m_bIsShown = !HasRightOnly;
    Page.m_Columns[PadColumn_Left][kLeftShoulder].m_bIsShown = !HasRightOnly;
    Page.m_Columns[PadColumn_Right][kRightShoulder].m_bIsShown = !HasLeftOnly;
    Page.m_Columns[PadColumn_Right][kRightTrigger].m_bIsShown = !HasLeftOnly;
    m_View.ShowPad(&Page);
}

OptionOverlay::Result OptionPadLayouts::Update(const MenuInput& Input, float)
{
    if (std::exchange(m_bAsks, false))
    {
        const bool IsYes = m_View.HasSaidYes();
        m_Copy.m_PadLayout = IsYes ? static_cast<uint8_t>(m_Layout) : m_View.GetSettings().m_PadLayout;
        m_View.ShowPad(nullptr);

        return IsYes ? Result::Store : Result::Closed;
    }

    const OptionArrow Arrow = FindDirection(m_View, Input);

    if (Arrow != OptionArrow::None)
    {
        m_Layout = (m_Layout + (Arrow == OptionArrow::Left ? kLayoutCount - 1 : 1)) % kLayoutCount;
        m_View.PlaySe(OptionSound::Change);
        Show();

        return Result::Open;
    }

    const bool IsDecided = Input.IsDecidePressed();

    if (IsDecided || (Input.IsCancelPressed() && m_Layout != m_View.GetSettings().m_PadLayout))
    {
        m_bAsks = true;
        m_View.PlaySe(IsDecided ? OptionSound::Decide : OptionSound::Back);
        m_View.OpenWindow(OverlayWindow_SaveLayout);
    }
    else if (Input.IsCancelPressed())
    {
        m_View.PlaySe(OptionSound::Back);
        m_View.ShowPad(nullptr);

        return Result::Closed;
    }

    return Result::Open;
}

// ---- The player's own buttons ----------------------------------------------------------------------------------------------------

/**
 * @brief What a button can be for, in the order of the list: magic keeps its buttons. 0x14048D950 and 0x140482CE0 (read). The last is ours.
 */
static constexpr uint8_t kChoices[] = { 3, 2, 0, 1, 14, 8, 9, 10, 13, 11, 12, kSwitchAction };

OptionPadButtons::OptionPadButtons(OptionView& View, SystemSaveData& Copy) : m_View(View), m_Copy(Copy)
{
    static constexpr int32_t kRowsWithCursor[] = { 5, 3, 6 };

    for (size_t Column = 0; Column < m_Selections.size(); ++Column)
    {
        m_Selections[Column].Reset(kRowsWithCursor[Column], ButtonSelectionController::Orientation::Vertical, 0);
    }

    m_Page.m_Layout = kOwnLayout;
    m_Page.m_Column = 0;
    m_Page.m_Row = 0;
    Show();
}

/** @brief 0x140488730 (read). */
void OptionPadButtons::Show(void)
{
    FillPadPage(m_Page, m_Copy.m_ActionButtons, GetButton(m_Copy, kSwitchAction));
    m_Page.m_Columns[PadColumn_Middle][kApplyRow] = { -1, kApplyText, true };
    m_Page.m_Columns[PadColumn_Right][kDefaultRow] = { -1, kDefaultText, true };

    // The buttons for magic belong to the picture with the usual ways only.
    for (size_t Column = 0; Column < m_Selections.size(); ++Column)
    {
        for (size_t Row = 0; Row < OptionPadPage::kRows; ++Row)
        {
            const bool IsBehind = Column != PadColumn_Middle && Row >= (Column == PadColumn_Left ? 5u : 6u);
            m_Page.m_Columns[Column][Row].m_bIsShown &= !IsBehind;
        }
    }

    m_View.ShowPad(&m_Page);
}

/** @brief To the side the cursor begins at the top again; with the mouse it goes where the pointer is. */
void OptionPadButtons::Move(const MenuInput& Input, float DeltaSeconds)
{
    const std::pair Before(m_Page.m_Column, m_Page.m_Row);
    const bool IsLeft = Input.IsLeftPressed();

    if (IsLeft || Input.IsRightPressed())
    {
        static constexpr int32_t kColumns = static_cast<int32_t>(OptionPadPage::kColumns);

        m_Page.m_Column = (m_Page.m_Column + (IsLeft ? kColumns - 1 : 1)) % kColumns;

        for (ButtonSelectionController& Selection : m_Selections)
        {
            Selection.SetSelection(0);
        }
    }
    else
    {
        const OptionView::PadPlace Place =
            Input.m_bHasMouseMoved ? m_View.FindPadPlaceAt(Input.m_MouseX, Input.m_MouseY) : OptionView::PadPlace();
        m_Page.m_Column = Place.m_Row >= 0 ? Place.m_Column : m_Page.m_Column;
        m_Selections[static_cast<size_t>(m_Page.m_Column)].Update(Input, Place.m_Row, DeltaSeconds);
    }

    m_Page.m_Row = m_Selections[static_cast<size_t>(m_Page.m_Column)].GetSelection();

    if (Before != std::pair(m_Page.m_Column, m_Page.m_Row))
    {
        m_View.PlaySe(OptionSound::Cursor);
        m_View.ShowPad(&m_Page);
    }
}

/** @brief The button goes to what was chosen, and what it was for before has none. 0x140482CE0 (read). */
void OptionPadButtons::Assign(void)
{
    const auto Button =
        static_cast<uint8_t>(m_Page.m_Columns[static_cast<size_t>(m_Page.m_Column)][static_cast<size_t>(m_Page.m_Row)].m_Button);
    const size_t Action = kChoices[static_cast<size_t>(m_Dialog.GetChosen())];

    if (GetButton(m_Copy, kSwitchAction) == Button)
    {
        m_Copy.m_SwitchButton = InputBindings::StoreSwitchButton(kNoButton);
    }

    std::ranges::replace(m_Copy.m_ActionButtons, Button, kNoButton);

    if (Action == kSwitchAction)
    {
        m_Copy.m_SwitchButton = Button == InputBindings::ReadSwitchButton(0) ? uint8_t{ 0 } : InputBindings::StoreSwitchButton(Button);
    }
    else
    {
        m_Copy.m_ActionButtons[Action] = Button;
    }

    m_Dialog.Close(m_View);
    Show();
}

/** @brief Whoever has no button for Kaine is not asked about it: the game itself can do without. */
void OptionPadButtons::AskToSave(bool Leaves)
{
    const bool HasGaps = std::ranges::any_of(m_Copy.m_ActionButtons, [](uint8_t Button) { return Button >= kButtonCount; });
    m_Question = !Leaves ? Question::Save : HasGaps ? Question::SaveAndLeaveWithGaps : Question::SaveAndLeave;
    m_View.OpenWindow(HasGaps ? OverlayWindow_HasGaps : OverlayWindow_SaveChanges);
}

/** @brief The part of 0x140499560 (read) that is about the pad. */
OptionOverlay::Result OptionPadButtons::Answer(void)
{
    const Question About = std::exchange(m_Question, Question::None);
    const bool IsYes = m_View.HasSaidYes();

    const auto Leave = [this](void)
    {
        std::ranges::copy(m_View.GetSettings().m_ActionButtons, std::begin(m_Copy.m_ActionButtons));
        m_Copy.m_SwitchButton = m_View.GetSettings().m_SwitchButton;
        m_View.ShowPad(nullptr);

        return Result::Closed;
    };

    switch (About)
    {
    case Question::Taken:
        if (IsYes)
        {
            Assign();
        }

        return Result::Open;

    case Question::Defaults:
        if (IsYes)
        {
            std::ranges::copy(m_View.GetPadLayout(0), std::begin(m_Copy.m_ActionButtons));
            m_Copy.m_SwitchButton = 0;
            Show();
        }

        return Result::Open;

    case Question::GoOn:
        return IsYes ? Result::Open : Leave();

    default:
        break;
    }

    if (!IsYes)
    {
        if (About == Question::SaveAndLeaveWithGaps)
        {
            m_Question = Question::GoOn;
            m_View.OpenWindow(OverlayWindow_GoOn);

            return Result::Open;
        }

        return About == Question::SaveAndLeave ? Leave() : Result::Open;
    }

    // Without a button for the main menu nobody could come back here, so that one is asked for. 0x140482430 (read).
    if (m_Copy.m_ActionButtons[static_cast<size_t>(InputAction::Menu)] >= kButtonCount)
    {
        m_View.OpenWindow(OverlayWindow_NoMenuButton);
        return Result::Open;
    }

    const uint8_t Switch = GetButton(m_Copy, kSwitchAction);
    const auto IsTwice = [this, Switch](uint8_t Button)
    { return Button != kNoButton && std::ranges::count(m_Copy.m_ActionButtons, Button) + (Button == Switch ? 1 : 0) > 1; };

    if (std::ranges::any_of(m_Copy.m_ActionButtons, IsTwice))
    {
        m_View.OpenWindow(OverlayWindow_ButtonTwice);
        return Result::Open;
    }

    m_Copy.m_PadLayout = kOwnLayout;
    m_View.ShowPad(nullptr);

    return Result::Store;
}

OptionOverlay::Result OptionPadButtons::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_Question != Question::None)
    {
        return Answer();
    }

    if (m_Dialog.IsOpen())
    {
        if (m_Dialog.Update(m_View, Input, DeltaSeconds))
        {
            const uint8_t Before = GetButton(m_Copy, kChoices[static_cast<size_t>(m_Dialog.GetChosen())]);
            const int32_t Button =
                m_Page.m_Columns[static_cast<size_t>(m_Page.m_Column)][static_cast<size_t>(m_Page.m_Row)].m_Button;
            m_View.PlaySe(OptionSound::Decide);

            // 0x140482B80 (read)
            if (Before < kButtonCount && Before != Button)
            {
                const int32_t Name = m_Dialog.GetRows()[static_cast<size_t>(m_Dialog.GetChosen())].m_NameText;
                m_Question = Question::Taken;
                m_View.OpenButtonWindow(OverlayWindow_IsTaken, Name, Before, static_cast<uint8_t>(Button));
                return Result::Open;
            }

            Assign();
        }
        else if (Input.IsCancelPressed())
        {
            m_View.PlaySe(OptionSound::Back);
            m_Dialog.Close(m_View);
        }

        return Result::Open;
    }

    Move(Input, DeltaSeconds);

    const OptionView::PadPlace Hit = Input.IsClicked() ? m_View.FindPadPlaceAt(Input.m_MouseX, Input.m_MouseY) : OptionView::PadPlace();
    const bool IsHit = Hit.m_Row >= 0 && Hit.m_Column == m_Page.m_Column && Hit.m_Row == m_Page.m_Row;

    if (Input.IsDecidePressed() || IsHit)
    {
        m_View.PlaySe(OptionSound::Decide);

        if (m_Page.m_Column == PadColumn_Right && m_Page.m_Row == kDefaultRow)
        {
            m_Question = Question::Defaults;
            m_View.OpenWindow(OverlayWindow_Defaults);
            return Result::Open;
        }

        if (m_Page.m_Column == PadColumn_Middle && m_Page.m_Row == kApplyRow)
        {
            AskToSave(false);
            return Result::Open;
        }

        std::vector<OptionDialogRow> Rows;

        for (const uint8_t Choice : kChoices)
        {
            Rows.push_back({ GetActionName(Choice), {}, false, GetButton(m_Copy, Choice) < kButtonCount });
        }

        m_Dialog.Open(m_View, std::move(Rows), 0);
    }
    else if (Input.IsCancelPressed())
    {
        m_View.PlaySe(OptionSound::Back);

        // 0x1404829E0 (inferred from its use): whether something differs from what is saved.
        const SystemSaveData& Saved = m_View.GetSettings();

        if (!std::ranges::equal(m_Copy.m_ActionButtons, Saved.m_ActionButtons) ||
            GetButton(m_Copy, kSwitchAction) != GetButton(Saved, kSwitchAction))
        {
            AskToSave(true);
            return Result::Open;
        }

        m_View.ShowPad(nullptr);

        return Result::Closed;
    }

    return Result::Open;
}

// ---- The keys --------------------------------------------------------------------------------------------------------------------

uint8_t* FindOptionKey(SystemSaveData& Settings, size_t Row) noexcept
{
    static constexpr size_t kWalkKeys = std::size(SystemSaveData().m_WalkKeys);

    struct Place
    {
        bool m_bIsAction; // what a pad has a button for
        uint8_t m_Index;
    };

    static constexpr Place kPlaces[kOptionKeyCount] = {
        { false, 0 }, { false, 1 }, { false, 2 }, { false, 3 },  { true, 0 },  { true, 1 },  { true, 3 },  { true, 2 }, { true, 14 },
        { false, 9 }, { false, 10 }, { true, 6 }, { true, 4 },   { true, 7 },  { true, 5 },  { false, 4 }, { false, 5 }, { false, 6 },
        { false, 7 }, { false, 8 }, { true, 8 },  { true, 9 },   { true, 10 }, { true, 13 }, { true, 11 }, { true, 12 },
    };

    if (Row >= kOptionKeyCount)
    {
        return nullptr;
    }

    const Place& Found = kPlaces[Row];

    if (Found.m_bIsAction)
    {
        return &Settings.m_ActionKeys[Found.m_Index];
    }

    return Found.m_Index < kWalkKeys ? &Settings.m_WalkKeys[Found.m_Index] : &Settings.m_OtherKeys[Found.m_Index - kWalkKeys];
}

uint8_t GetOptionKey(const SystemSaveData& Settings, size_t Row) noexcept
{
    if (Row == kSwitchKeyRow)
    {
        return InputBindings::ReadSwitchKey(Settings.m_SwitchKey);
    }

    const uint8_t* const pKey = FindOptionKey(const_cast<SystemSaveData&>(Settings), Row); // only read

    return pKey != nullptr ? *pKey : InputBindings::kNothing;
}

void PutOptionKey(SystemSaveData& Settings, size_t Row, uint8_t Key) noexcept
{
    if (Row == kSwitchKeyRow)
    {
        Settings.m_SwitchKey = Key == InputBindings::ReadSwitchKey(0) ? uint8_t{ 0 } : InputBindings::StoreSwitchKey(Key);
    }
    else if (uint8_t* const pKey = FindOptionKey(Settings, Row))
    {
        *pKey = Key;
    }
}

/** @brief The key for Kaine counts like the others, the usual one too: without a word it would give way to the action with the same key. */
bool HasOptionKeyTwice(const SystemSaveData& Settings) noexcept
{
    std::array<uint8_t, tp::hid::kKeyCount> Counts = {};

    using Keys = std::span<const uint8_t>;

    for (const Keys Group : { Keys(Settings.m_ActionKeys), Keys(Settings.m_WalkKeys), Keys(Settings.m_OtherKeys) })
    {
        for (const uint8_t Key : Group)
        {
            ++Counts[Key];
        }
    }

    if (const uint8_t Switch = GetOptionKey(Settings, kSwitchKeyRow); Switch != InputBindings::kNothing)
    {
        ++Counts[Switch];
    }

    return std::ranges::any_of(Counts, [](uint8_t Count) { return Count > 1; });
}

OptionKeyQuestion::OptionKeyQuestion(OptionView& View, SystemSaveData& Copy, size_t Row) : m_View(View), m_Copy(Copy), m_Row(Row)
{
    m_View.ShowKeyQuestion(GetOptionKey(Copy, Row));
}

OptionOverlay::Result OptionKeyQuestion::Update(const MenuInput& Input, float)
{
    using tp::hid::KeyCode;

    // A key that is there twice, or not at all, on such a keyboard.
    static constexpr uint32_t kAzerty = 1;
    static constexpr uint32_t kQwertz = 2;

    const std::optional<uint8_t> Pressed = m_View.FindPressedKey();

    if (!Pressed)
    {
        if (!Input.IsCancelPressed())
        {
            return Result::Open;
        }

        m_View.PlaySe(OptionSound::Back);
        m_View.ShowKeyQuestion(std::nullopt);

        return Result::Closed;
    }

    m_View.PlaySe(OptionSound::Decide);
    const auto Key = static_cast<KeyCode>(*Pressed);

    if (Key == KeyCode::Enter || Key == KeyCode::Escape)
    {
        m_View.ShowKeyQuestion(std::nullopt);
        return Result::Closed;
    }

    const bool IsUnknownKey = (m_Copy.m_KeyboardLayout == kAzerty && Key == KeyCode::Oem7) ||
                              (m_Copy.m_KeyboardLayout == kQwertz && Key == KeyCode::Oem5) || Key >= KeyCode::Kana;

    if (IsUnknownKey)
    {
        m_View.OpenWindow(OverlayWindow_KeyRefused);
        return Result::Open;
    }

    PutOptionKey(m_Copy, m_Row, *Pressed);
    m_View.ShowKeyQuestion(std::nullopt);

    return Result::Closed;
}

uint8_t MoveKeyToKeyboard(uint8_t Key, uint32_t From, uint32_t To) noexcept
{
    using tp::hid::KeyCode;

    struct Pair
    {
        KeyCode m_Usual;
        KeyCode m_Other;
    };

    static constexpr Pair kAzerty[] = {
        { KeyCode::A, KeyCode::Q },       { KeyCode::M, KeyCode::OemComma },         { KeyCode::Q, KeyCode::A },
        { KeyCode::W, tp::hid::GetLetterKey('z') }, { tp::hid::GetLetterKey('z'), KeyCode::W }, { KeyCode::Oem1, KeyCode::Oem3 },
        { KeyCode::OemPlus, KeyCode::M }, { KeyCode::OemComma, KeyCode::OemPeriod }, { KeyCode::OemPeriod, KeyCode::Oem2 },
        { KeyCode::OemMinus, KeyCode::Oem4 }, { KeyCode::Oem2, KeyCode::Oem8 },      { KeyCode::Oem7, KeyCode::OemPlus },
        { KeyCode::Oem3, KeyCode::Oem6 }, { KeyCode::Oem4, KeyCode::Oem1 },          { KeyCode::Oem6, KeyCode::Oem5 },
    };

    static constexpr Pair kQwertz[] = {
        { tp::hid::GetLetterKey('y'), tp::hid::GetLetterKey('z') },
        { tp::hid::GetLetterKey('z'), tp::hid::GetLetterKey('y') },
        { KeyCode::Oem1, KeyCode::Oem7 },
        { KeyCode::OemPlus, KeyCode::Oem3 },
        { KeyCode::OemMinus, KeyCode::Oem4 },
        { KeyCode::Oem2, KeyCode::OemMinus },
        { KeyCode::Oem7, KeyCode::Oem6 },
        { KeyCode::Oem3, KeyCode::Oem1 },
        { KeyCode::Oem4, KeyCode::OemPlus },
        { KeyCode::Oem6, KeyCode::Oem2 },
        { KeyCode::Oem5, KeyCode::Unknown0xFF },
    };

    static constexpr std::span<const Pair> kKeyboards[] = { {}, kAzerty, kQwertz };

    const auto Find = [](uint32_t Keyboard, KeyCode Pair::*Given, KeyCode Pair::*Wanted, uint8_t Which)
    {
        const std::span<const Pair> Pairs = Keyboard < std::size(kKeyboards) ? kKeyboards[Keyboard] : std::span<const Pair>();
        const auto Found = std::ranges::find(Pairs, static_cast<KeyCode>(Which), Given);

        return Found != Pairs.end() ? static_cast<uint8_t>((*Found).*Wanted) : Which;
    };

    if (From == To)
    {
        return Key;
    }

    return Find(To, &Pair::m_Usual, &Pair::m_Other, Find(From, &Pair::m_Other, &Pair::m_Usual, Key));
}
