#include "game/TitleMenu.h"

#include <algorithm>
#include <array>
#include <iterator>

#include "capgras/Log.h"
#include "game/GameDifficult.h"

static constexpr float kShortLogoSeconds = 2.0f;   // 0x1404EFAB0, for the two warnings
static constexpr float kLogoSeconds = 5.0f;        // 0x1404EFAB0, and what any button sets the timer to
static constexpr float kAfterLogosSeconds = 1.0f;  // 0x1404EFAB0
static constexpr float kMovieAfterSeconds = 30.0f; // 0x1404F12A0
static constexpr float kFirstRepeatSeconds = 0.2f; // 0x1404EEF50
static constexpr float kNextRepeatSeconds = 0.09f; // 0x1404EEF50

static constexpr uint32_t kNoSaveLanguage = 10;    // 0x1404F14A0, besides 0
static constexpr int32_t kPressAnyButtonIndex = 1; // the text is on the second of the four buttons
static constexpr uint32_t kLanguageCount = 9;
static constexpr uint32_t kTextCount = 9;

static constexpr const char* kTitlePack = "ui/tanda/menu/title/title_menu";
static constexpr const char* kLogoPack = "ui/tanda/logo/logo";
static constexpr const char* kFilterPack = "ui/tanda/common/filter";

static constexpr TitleNode kLogos[] = { TitleNode::Warning, TitleNode::Warning2, TitleNode::SquareEnix, TitleNode::Toylogic };
static constexpr TitleNode kButtons[] = { TitleNode::Button1, TitleNode::Button2, TitleNode::Button3, TitleNode::Button4,
                                          TitleNode::Button5 };

static constexpr std::array kMainMenuTexts = { TitleText::NewGame, TitleText::LoadGame, TitleText::Chapters, TitleText::Settings,
                                               TitleText::Quit };
static constexpr std::array kPressAnyButtonTexts = { TitleText::None, TitleText::PressAnyButton, TitleText::None, TitleText::None,
                                                     TitleText::None };
static constexpr std::array kDifficultyTexts = { TitleText::Easy, TitleText::Normal, TitleText::Hard, TitleText::None, TitleText::None };

// The order of the numbers in TitleText and TextLanguage; the names of the layers are the files'.
static constexpr const char* kTextNames[kTextCount] = { "start", "newgame", "loadgame", "easy", "normal",
                                                        "hard",  "setting", "switch",   "quit" };
static constexpr const char* kLanguageSuffixes[kLanguageCount] = { "",      "_02en", "_03fr", "_04de", "_05it",
                                                                   "_06es", "_08cs", "_09ct", "_10ha" };

/** @brief A layer of a button that holds one picture per text and language, and how the pictures' names begin. */
struct TextLayer
{
    const char* m_Layer;
    const char* m_Prefix;
};

static constexpr TextLayer kTextLayers[] = {
    { "on_txtimg", "on_" },
    { "off_txtimg", "off_" },
    { "enter_txtimg", "on_" },
};

/** @brief A layer that belongs to one language. */
struct LanguageLayer
{
    TextLanguage m_Language;
    const char* m_Layer;
};

static constexpr LanguageLayer kRubyLayers[] = {
    { TextLanguage::Japanese, "rubi_01jp" },
    { TextLanguage::SimplifiedChinese, "rubi_08cs" },
    { TextLanguage::TraditionalChinese, "rubi_09ct" },
    { TextLanguage::Korean, "rubi_10ha" },
};

const char* GetTitleMarkerName(TitleMarker Marker) noexcept
{
    switch (Marker)
    {
    case TitleMarker::Open:
        return "open";
    case TitleMarker::Show:
        return "show";
    case TitleMarker::Close:
        return "close";
    case TitleMarker::Hide:
        return "hide";
    case TitleMarker::Normal:
        return "normal";
    case TitleMarker::Select:
        return "select";
    case TitleMarker::Enter:
        return "enter";
    case TitleMarker::In:
        return "in";
    case TitleMarker::Out:
        return "out";
    case TitleMarker::Black:
        return "black";
    case TitleMarker::BlackOpen:
        return "black_open";
    case TitleMarker::BlackClose:
        return "black_close";
    }

    return "";
}

TitleNodePath GetTitleNodePath(TitleNode Node) noexcept
{
    switch (Node)
    {
    case TitleNode::Title:
        return { kTitlePack, "title" };
    case TitleNode::MenuList:
        return { kTitlePack, "title/menu_list" };
    case TitleNode::Button1:
        return { kTitlePack, "title/menu_list/menu_btn_01" };
    case TitleNode::Button2:
        return { kTitlePack, "title/menu_list/menu_btn_02" };
    case TitleNode::Button3:
        return { kTitlePack, "title/menu_list/menu_btn_03" };
    case TitleNode::Button4:
    case TitleNode::Button5:
        return { kTitlePack, "title/menu_list/menu_btn_04" };
    case TitleNode::Warning:
        return { kLogoPack, "logo/warning" };
    case TitleNode::Warning2:
        return { kLogoPack, "logo/warning_2" };
    case TitleNode::SquareEnix:
        return { kLogoPack, "logo/sqex" };
    case TitleNode::Toylogic:
        return { kLogoPack, "logo/toylogic" };
    case TitleNode::LogoBackground:
        return { kLogoPack, "logo/bg" };
    case TitleNode::Fade:
        return { kFilterPack, "filter" };
    }

    return { "", "" };
}

int32_t TitleMenuView::FindButtonAt(float, float) const
{
    capgras::NotBuilt(0x140089DF0, "the areas of the title's buttons for the mouse");

    return -1;
}

void TitleMenuView::PlaySe(TitleSound)
{
    capgras::NotBuilt(0x1403CAA30, "sound effects by number");
}

void TitleMenuView::PlayBgm(uint32_t)
{
    capgras::NotBuilt(0x1403CA110, "music by number");
}

void TitleMenuView::StopBgm(float) {}

void TitleMenuView::OpenDialog(TitleDialog)
{
    capgras::Log("a yes/no window that is not shown: quit is answered with yes, the automatic battle mode with no");
}

DialogAnswer TitleMenuView::GetDialogAnswer(TitleDialog Dialog)
{
    return Dialog == TitleDialog::Quit ? DialogAnswer::Yes : DialogAnswer::No;
}

void TitleMenuView::OpenMessage(TitleMessage Message)
{
    capgras::Log("a message that is not shown: number %u", static_cast<uint32_t>(Message));
}

void TitleMenuView::StartMovie(const char*)
{
    capgras::NotBuilt(0x1403D4F60, "movies: the title's attract movie ends at once");
}

TitleMenuRootSequence::TitleMenuRootSequence(TitleMenuView& View, TextLanguage Language, const TitleSaveInfo& Saves)
    : m_View(View), m_Language(Language), m_Saves(Saves), m_Chapters(View)
{
}

/**
 * @brief With what the widgets do when they are made: 0x1404F1D80 (logos), 0x1404F1C00 (title), 0x1404F1A80 (list), 0x1404F19C0
 * (button), all read.
 */
void TitleMenuRootSequence::Start(StartMode Mode)
{
    for (const TitleNode Logo : kLogos)
    {
        m_View.PlayMarker(Logo, TitleMarker::Hide, true);
    }

    m_View.PlayMarker(TitleNode::LogoBackground, TitleMarker::Hide, true);
    m_View.SetLayerVisible(TitleNode::Warning2, "", false);

    for (const TitleNode Button : kButtons)
    {
        m_View.PlayMarker(Button, TitleMarker::Normal, true);
    }

    SetButtons(kPressAnyButtonTexts, kPressAnyButtonIndex);
    m_View.PlayMarker(TitleNode::MenuList, TitleMarker::Show, false);
    m_View.PlayMarker(TitleNode::Title, TitleMarker::Hide, false);

    if (Mode == StartMode::Logos)
    {
        m_State = State::Logos;
        ShowLogo(m_Language == TextLanguage::Japanese ? TitleNode::Warning2 : TitleNode::SquareEnix);

        if (!m_View.IsAtMarker(TitleNode::LogoBackground, TitleMarker::Show))
        {
            m_View.PlayMarker(TitleNode::LogoBackground, TitleMarker::In, true);
        }
    }
    else
    {
        m_State = Mode == StartMode::MainMenu ? State::MainMenu : State::PressAnyButton;
        m_bOpensTitle = true;
        SetLanguageLayers();
    }

    if (Mode == StartMode::MainMenu)
    {
        SetButtons(kMainMenuTexts, m_Selection);
    }

    m_View.PlayMarker(TitleNode::Fade, TitleMarker::Black, true);
}

bool TitleMenuRootSequence::IsInTransition(void) const
{
    const auto IsAt = [this](TitleNode Node, TitleMarker Marker) { return m_View.IsAtMarker(Node, Marker); };

    for (const TitleNode Logo : kLogos)
    {
        if (IsAt(Logo, TitleMarker::In) || IsAt(Logo, TitleMarker::Out))
        {
            return true;
        }
    }

    for (const TitleNode Button : kButtons)
    {
        if (IsAt(Button, TitleMarker::Enter))
        {
            return true;
        }
    }

    return IsAt(TitleNode::Title, TitleMarker::Open) || IsAt(TitleNode::Title, TitleMarker::Close) ||
           IsAt(TitleNode::MenuList, TitleMarker::Open) || IsAt(TitleNode::MenuList, TitleMarker::Close) ||
           IsAt(TitleNode::Fade, TitleMarker::BlackOpen);
}

bool TitleMenuRootSequence::IsListening(void) const
{
    const bool IsBusy = m_State == State::LoadSettings || m_State == State::CheckDlc || m_bOpensTitle || m_bFillsMenu || m_bIsLeaving;

    return !m_bIsDone && !IsBusy && !IsInTransition();
}

void TitleMenuRootSequence::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (m_bIsDone || IsInTransition())
    {
        return;
    }

    if (m_bOpensTitle)
    {
        m_bOpensTitle = false;
        OpenNode(TitleNode::Title);
        SetFade();
        return;
    }

    if (m_bFillsMenu)
    {
        FinishEnterMenu();
        return;
    }

    if (m_bIsLeaving)
    {
        StopMusic();
        m_bIsDone = true;
        return;
    }

    if (m_State == State::PressAnyButton || m_State == State::MainMenu || m_State == State::Difficulty)
    {
        UpdateMusic();
    }

    switch (m_State)
    {
    case State::Logos:
        UpdateLogos(Input, DeltaSeconds);
        break;
    case State::Movie:
        UpdateMovie(Input);
        break;
    case State::PressAnyButton:
        UpdatePressAnyButton(Input, DeltaSeconds);
        break;
    case State::LoadSettings:
        UpdateLoadSettings();
        break;
    case State::MainMenu:
        UpdateMainMenu(Input, DeltaSeconds);
        break;
    case State::Difficulty:
        UpdateDifficulty(Input, DeltaSeconds);
        break;
    case State::Chapters:
        UpdateChapters(Input, DeltaSeconds);
        break;
    case State::CheckDlc:
    case State::Rename:
        // Nothing leads here without a system save.
        break;
    }
}

/**
 * @brief The last ending seen has its own music, except for one, which is silent; a new player hears nothing, and neither does one who has
 * the setting off. 0x1404EF4A7 (read).
 */
void TitleMenuRootSequence::UpdateMusic(void)
{
    struct EndingMusic
    {
        uint32_t m_Flag;
        int32_t m_Number;
    };

    static constexpr EndingMusic kMusic[] = { { 0x20, 130230 }, { 0x08, kNoMusic }, { 0x04, 130220 }, { 0x02, 130210 }, { 0x01, 130200 } };
    int32_t Wanted = kNoMusic;

    for (const EndingMusic& Entry : kMusic)
    {
        if (m_Saves.m_bHasMusic && (m_Saves.m_Endings & Entry.m_Flag) != 0)
        {
            Wanted = Entry.m_Number;
            break;
        }
    }

    if (Wanted == m_Music)
    {
        return;
    }

    if (Wanted == kNoMusic)
    {
        StopMusic();
        return;
    }

    m_Music = Wanted;
    m_bIsMusicPlaying = true;
    m_View.PlayBgm(static_cast<uint32_t>(Wanted));
}

void TitleMenuRootSequence::StopMusic(void)
{
    static constexpr float kFadeSeconds = 1.0f; // ours: retail says -1, for a length that its sound code chooses

    if (m_bIsMusicPlaying)
    {
        m_View.StopBgm(kFadeSeconds);
    }

    m_Music = kNoMusic;
    m_bIsMusicPlaying = false;
}

/** @brief The waits of 0x1404EFAB0: the time is tested before it is added, so a wait ends in the frame after it is over. */
bool TitleMenuRootSequence::HasWaited(float Seconds, float DeltaSeconds)
{
    if (m_Timer > Seconds)
    {
        m_Timer = 0.0f;
        return true;
    }

    m_Timer += DeltaSeconds;

    return false;
}

/**
 * @brief 0x1404EFAB0 (read), without the health warning, which a flag that is always 0 in this build turns on. Retail's is a coroutine
 * with 14 steps; ours are these five.
 */
void TitleMenuRootSequence::UpdateLogos(const MenuInput& Input, float DeltaSeconds)
{
    enum Step : int32_t
    {
        STEP_WAIT = 0,
        STEP_NEXT = 1,
        STEP_LAST_WAIT = 2,
    };

    if (Input.m_bHasAnyButton && m_Step != STEP_LAST_WAIT)
    {
        m_Timer = kLogoSeconds;
    }

    switch (m_Step)
    {
    case STEP_WAIT:
        if (HasWaited(m_Logo == TitleNode::Warning2 ? kShortLogoSeconds : kLogoSeconds, DeltaSeconds))
        {
            CloseNode(m_Logo);
            m_Step = STEP_NEXT;
        }

        break;
    case STEP_NEXT:
        if (m_Logo == TitleNode::Toylogic)
        {
            // 0x1404F2690
            if (!m_View.IsAtMarker(TitleNode::LogoBackground, TitleMarker::Hide))
            {
                m_View.PlayMarker(TitleNode::LogoBackground, TitleMarker::Out, true);
            }

            m_Timer = 0.0f;
            m_Step = STEP_LAST_WAIT;
        }
        else
        {
            ShowLogo(m_Logo == TitleNode::Warning2 ? TitleNode::SquareEnix : TitleNode::Toylogic);
            m_Step = STEP_WAIT;
        }

        break;
    case STEP_LAST_WAIT:
        if (HasWaited(kAfterLogosSeconds, DeltaSeconds))
        {
            m_Step = 0;
            EndLogos();
        }

        break;
    }
}

void TitleMenuRootSequence::EndLogos(void)
{
    m_State = State::PressAnyButton;
    SetLanguageLayers();
    OpenNode(TitleNode::Title);
    SetFade();
}

/** @brief 0x1404F0620 (read): the two movies take turns; any pad button or Escape ends one. */
void TitleMenuRootSequence::UpdateMovie(const MenuInput& Input)
{
    enum Step : int32_t
    {
        STEP_START = 0,
        STEP_PLAY = 1,
    };

    if (m_Step == STEP_START)
    {
        m_View.StartMovie(m_bIsReplicantMovie ? "MOVIE_ATRACT_REPLICANT" : "MOVIE_ATRACT_GESTALT");
        m_bIsReplicantMovie = !m_bIsReplicantMovie;
        m_Step = STEP_PLAY;

        // 0x140449680
        if (!m_View.IsAtMarker(TitleNode::Fade, TitleMarker::Hide))
        {
            m_View.PlayMarker(TitleNode::Fade, TitleMarker::BlackClose, false);
        }

        return;
    }

    if (m_View.IsMoviePlaying())
    {
        if (Input.m_bHasAnyPadButton || (Input.m_bIsActive && (Input.m_KeyCancel & BUTTON_PRESSED) != 0))
        {
            m_View.SkipMovie();
        }

        return;
    }

    m_View.PlayMarker(TitleNode::Fade, TitleMarker::Black, true);
    m_Step = 0;
    m_State = State::PressAnyButton;
    OpenNode(TitleNode::Title);
    SetFade();
}

/** @brief 0x1404F12A0 (read). */
void TitleMenuRootSequence::UpdatePressAnyButton(const MenuInput& Input, float DeltaSeconds)
{
    if (m_bWasButtonPressed)
    {
        m_bWasButtonPressed = false;
        PlayEnter(m_Selection);
        m_State = State::LoadSettings;
        m_Step = 0;
        m_View.PlaySe(TitleSound::GameStart);
        return;
    }

    UpdateSelection(Input, DeltaSeconds);

    if (Input.m_bHasAnyButton)
    {
        m_bWasButtonPressed = true;
        m_Timer = 0.0f;
        return;
    }

    m_Timer += DeltaSeconds;

    if (m_Timer >= kMovieAfterSeconds)
    {
        CloseNode(TitleNode::Title);
        m_State = State::Movie;
        m_Timer = 0.0f;

        // 0x140449710
        if (!m_View.IsAtMarker(TitleNode::Fade, TitleMarker::Black))
        {
            m_View.PlayMarker(TitleNode::Fade, TitleMarker::BlackOpen, false);
        }
    }
}

/**
 * @brief 0x1404F14A0 (read): loads the system save or makes one. Ours was read when the program started, is never written, and goes the
 * way retail goes when that went well and the DLC is as it was.
 */
void TitleMenuRootSequence::UpdateLoadSettings(void)
{
    const uint32_t LastLanguage = m_Saves.m_LastSaveLanguage;

    // The player's name was written with another language's letters.
    if (m_Saves.m_bHasSave && !m_Saves.m_bIsNewGameLocked && LastLanguage != 0 && LastLanguage != kNoSaveLanguage &&
        LastLanguage != static_cast<uint32_t>(m_Language))
    {
        capgras::NotBuilt(0x1404F09E0, "asking for new names in the save files after a change of language");
    }

    EnterMenu(State::MainMenu);
}

/** @brief The list closes, and when it is gone FinishEnterMenu changes its texts. 0x1404F2620 (read). */
void TitleMenuRootSequence::EnterMenu(State NewState)
{
    m_State = NewState;
    CloseNode(TitleNode::MenuList);
    m_bFillsMenu = true;
}

/** @brief The part of 0x1404EF2B0 from 0x1404EF2FB on, with 0x1404F3230 and 0x1404F2ED0 (read). */
void TitleMenuRootSequence::FinishEnterMenu(void)
{
    m_bFillsMenu = false;

    if (m_State == State::MainMenu)
    {
        const int32_t Selection = m_Saves.m_bHasSave ? 1 : 0;
        SetButtons(kMainMenuTexts, Selection);
    }
    else
    {
        SetButtons(kDifficultyTexts,
                   static_cast<int32_t>(Difficulty::Normal));
    }

    OpenNode(TitleNode::MenuList);
}

/** @brief 0x1404F1020 (read). */
void TitleMenuRootSequence::UpdateMainMenu(const MenuInput& Input, float DeltaSeconds)
{
    enum Entry : int32_t
    {
        ENTRY_NEW_GAME = 0,
        ENTRY_LOAD_GAME = 1,
        ENTRY_CHAPTERS = 2, // ours; the next two are 2 and 3 in retail
        ENTRY_SETTINGS = 3,
        ENTRY_QUIT = 4,
    };

    if (m_View.IsMessageOpen())
    {
        return;
    }

    if (m_bWaitsForDialog)
    {
        UpdateDialog();
        return;
    }

    if (UpdateSelection(Input, DeltaSeconds))
    {
        m_View.PlaySe(TitleSound::Cursor);
    }

    if (IsDecided(Input))
    {
        switch (m_Selection)
        {
        case ENTRY_NEW_GAME:
            if (m_Saves.m_bIsNewGameLocked)
            {
                m_View.OpenMessage(TitleMessage::NewGameLocked);
            }
            else
            {
                PlayEnter(m_Selection);
                EnterMenu(State::Difficulty);
            }

            break;
        case ENTRY_LOAD_GAME:
            PlayEnter(m_Selection);
            LeaveWith(Result::LoadGame, true);
            break;
        case ENTRY_CHAPTERS:
            m_Chapters.Open();
            m_State = State::Chapters;
            break;
        case ENTRY_SETTINGS:
            PlayEnter(m_Selection);
            LeaveWith(Result::Settings, true);
            break;
        case ENTRY_QUIT:
            OpenDialog(TitleDialog::Quit);
            break;
        }

        m_View.PlaySe(TitleSound::Decide);
        return;
    }

    if (Input.IsCancelPressed())
    {
        SetButtons(kPressAnyButtonTexts, kPressAnyButtonIndex);
        m_State = State::PressAnyButton;
        m_View.PlaySe(TitleSound::Cancel);
    }
}

/** @brief Ours. */
void TitleMenuRootSequence::UpdateChapters(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_Chapters.Update(Input, DeltaSeconds))
    {
    case ChapterMenu::Answer::Begin:
        LeaveWith(Result::Chapter, true);
        break;
    case ChapterMenu::Answer::Back:
        m_State = State::MainMenu;
        break;
    default:
        break;
    }
}

/** @brief 0x1404F0DE0 (read). That the memory of the last game is cleared here is left to whoever has opened the title. */
void TitleMenuRootSequence::UpdateDifficulty(const MenuInput& Input, float DeltaSeconds)
{
    if (m_bWaitsForDialog)
    {
        UpdateDialog();
        return;
    }

    if (UpdateSelection(Input, DeltaSeconds))
    {
        m_View.PlaySe(TitleSound::Cursor);
    }

    if (IsDecided(Input))
    {
        PlayEnter(m_Selection);
        m_Difficulty = static_cast<Difficulty>(m_Selection);
        snow::GameDifficult::GetInstance().SetLevel(static_cast<snow::GameDifficult::Level>(m_Selection));

        if (m_Difficulty == Difficulty::Easy)
        {
            OpenDialog(TitleDialog::AutoBattle);
        }
        else
        {
            LeaveWith(Result::NewGame, true);
        }

        m_View.PlaySe(TitleSound::Decide);
        return;
    }

    if (Input.IsCancelPressed())
    {
        SetButtons(kMainMenuTexts, 0);
        m_State = State::MainMenu;
        m_View.PlaySe(TitleSound::Cancel);
    }
}

void TitleMenuRootSequence::OpenDialog(TitleDialog Dialog)
{
    m_Dialog = Dialog;
    m_bWaitsForDialog = true;
    m_View.OpenDialog(Dialog);
}

/** @brief 0x1404EF770 (read). */
void TitleMenuRootSequence::UpdateDialog(void)
{
    const DialogAnswer Answer = m_View.GetDialogAnswer(m_Dialog);

    if (Answer == DialogAnswer::Pending)
    {
        return;
    }

    m_bWaitsForDialog = false;

    if (m_Dialog == TitleDialog::Quit)
    {
        m_bIsQuitRequested = Answer == DialogAnswer::Yes;
        return;
    }

    if (Answer == DialogAnswer::Yes)
    {
        capgras::NotBuilt(0x14048F6E0, "the options on top of the title, at the automatic battle mode");
    }

    LeaveWith(Result::NewGame, true);

    if (!m_View.IsAtMarker(TitleNode::Fade, TitleMarker::Black))
    {
        m_View.PlayMarker(TitleNode::Fade, TitleMarker::BlackOpen, false);
    }
}

void TitleMenuRootSequence::LeaveWith(Result Choice, bool IsClosing)
{
    m_Result = Choice;
    m_bIsLeaving = true;

    if (IsClosing)
    {
        CloseNode(TitleNode::Title);
    }
}

/**
 * @brief 0x1404EF120 (read): the directions in this order, the first one that is held wins; without one the mouse, when it moved.
 * @return whether the selection changed.
 */
bool TitleMenuRootSequence::UpdateSelection(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Before = m_Selection;

    if (Input.m_bIsActive)
    {
        const uint8_t KeysUp = static_cast<uint8_t>(Input.m_KeyUp | Input.m_KeyForward);
        const uint8_t KeysDown = static_cast<uint8_t>(Input.m_KeyDown | Input.m_KeyBack);
        const bool HasStepped = StepSelection(Input.m_PadUp, -1, DeltaSeconds) || StepSelection(Input.m_PadDown, 1, DeltaSeconds) ||
                                StepSelection(Input.m_StickUp, -1, DeltaSeconds) || StepSelection(Input.m_StickDown, 1, DeltaSeconds) ||
                                StepSelection(KeysUp, -1, DeltaSeconds) || StepSelection(KeysDown, 1, DeltaSeconds);

        if (!HasStepped && Input.m_bHasMouseMoved)
        {
            const int32_t Found = m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY);

            if (Found >= 0 && Found < kButtonCount && IsButtonEnabled(Found))
            {
                m_Selection = Found;
            }
        }
    }

    ApplySelection();

    return m_Selection != Before;
}

/**
 * @brief 0x1404EEF50 (read): one step when the button goes down, then again after 0.2 seconds and every 0.09 seconds. All directions
 * share one timer.
 * @return whether the button is held, which keeps the later directions from being asked.
 */
bool TitleMenuRootSequence::StepSelection(uint8_t Button, int32_t Direction, float DeltaSeconds)
{
    const bool IsPressed = (Button & BUTTON_PRESSED) != 0;
    const bool IsHeld = (Button & BUTTON_HELD) != 0;

    if (IsPressed)
    {
        m_RepeatTime = 0.0f;
        m_RepeatDelay = kFirstRepeatSeconds;
    }
    else if (IsHeld)
    {
        m_RepeatTime += DeltaSeconds;
    }
    else
    {
        return false;
    }

    if (m_RepeatTime > m_RepeatDelay)
    {
        m_RepeatTime = 0.0f;
        m_RepeatDelay = kNextRepeatSeconds;
    }
    else if (!IsPressed)
    {
        return IsHeld;
    }

    for (int32_t Distance = 1; Distance <= kButtonCount; ++Distance)
    {
        const int32_t Candidate = (m_Selection + kButtonCount + (Direction * Distance) % kButtonCount) % kButtonCount;

        if (IsButtonEnabled(Candidate))
        {
            m_Selection = Candidate;
            break;
        }
    }

    return IsHeld;
}

/** @brief 0x1400891A0 with 0x1400891F0 (read). */
bool TitleMenuRootSequence::IsDecided(const MenuInput& Input) const
{
    return Input.IsDecidePressed() || (Input.IsClicked() && m_View.FindButtonAt(Input.m_MouseX, Input.m_MouseY) == m_Selection);
}

/** @brief 0x1400832F0 with 0x14008A0D0 (read): in every frame, for the enabled buttons. */
void TitleMenuRootSequence::ApplySelection(void)
{
    for (int32_t Button = 0; Button < kButtonCount; ++Button)
    {
        if (IsButtonEnabled(Button))
        {
            m_View.PlayMarker(kButtons[Button], Button == m_Selection ? TitleMarker::Select : TitleMarker::Normal, false);
        }
    }
}

/** @brief Slot 3 of the widgets, 0x140088230 (read). */
void TitleMenuRootSequence::OpenNode(TitleNode Node)
{
    if (!m_View.IsAtMarker(Node, TitleMarker::Show))
    {
        m_View.PlayMarker(Node, TitleMarker::Open, false);
    }
}

/** @brief Slot 4 of the widgets, 0x1400882C0, and of the logos, 0x1404F22C0 (read). */
void TitleMenuRootSequence::CloseNode(TitleNode Node)
{
    const bool IsLogo = std::find(std::begin(kLogos), std::end(kLogos), Node) != std::end(kLogos);

    if (!m_View.IsAtMarker(Node, TitleMarker::Hide))
    {
        m_View.PlayMarker(Node, IsLogo ? TitleMarker::Out : TitleMarker::Close, false);
    }
}

/** @brief Slot 3 of the logos, 0x1404F2180 (read). */
void TitleMenuRootSequence::ShowLogo(TitleNode Logo)
{
    m_Logo = Logo;

    if (!m_View.IsAtMarker(Logo, TitleMarker::Show))
    {
        m_View.PlayMarker(Logo, TitleMarker::In, false);
    }

    m_View.SetLayerVisible(TitleNode::Warning2, "", Logo == TitleNode::Warning2);
}

/** @brief 0x1404F27E0 (read). */
void TitleMenuRootSequence::PlayEnter(int32_t Button)
{
    m_View.PlayMarker(kButtons[Button], TitleMarker::Enter, true);
}

/** @brief 0x1404EF6C0 (read): the 3D scene is only seen with the flags of two endings; without a save nothing changes. */
void TitleMenuRootSequence::SetFade(void)
{
    if (m_Saves.m_bShowsScene && !m_View.IsAtMarker(TitleNode::Fade, TitleMarker::Hide))
    {
        m_View.PlayMarker(TitleNode::Fade, TitleMarker::BlackClose, false);
    }
}

/** @brief 0x1404F3230 (main menu), 0x1404F2ED0 (difficulty) and 0x1404F3590 (press any button), read: a button without a text is off. */
void TitleMenuRootSequence::SetButtons(const TextSet& Texts, int32_t Selection)
{
    for (int32_t Button = 0; Button < kButtonCount; ++Button)
    {
        const TitleText Text = Texts[static_cast<size_t>(Button)];
        SetButtonText(Button, Text);
        m_Texts[static_cast<size_t>(Button)] = Text;
        m_IsEnabled[static_cast<size_t>(Button)] = Text != TitleText::None;
    }

    m_Selection = Selection;
    ApplySelection();
}

/** @brief 0x1404F28E0 (read). */
void TitleMenuRootSequence::SetButtonText(int32_t Button, TitleText Text)
{
    const uint32_t LanguageIndex = static_cast<uint32_t>(m_Language) - 1;
    std::string Path;

    for (const TextLayer& Layer : kTextLayers)
    {
        for (uint32_t TextIndex = 0; TextIndex < kTextCount; ++TextIndex)
        {
            for (uint32_t Language = 0; Language < kLanguageCount; ++Language)
            {
                Path = Layer.m_Layer;
                Path += '/';
                Path += Layer.m_Prefix;
                Path += kTextNames[TextIndex];
                Path += kLanguageSuffixes[Language];

                const bool IsVisible = TextIndex == static_cast<uint32_t>(Text) && Language == LanguageIndex;
                m_View.SetLayerVisible(kButtons[Button], Path.c_str(), IsVisible);
            }
        }

        // The second Italian "press any button" is never used.
        Path = Layer.m_Layer;
        Path += '/';
        Path += Layer.m_Prefix;
        Path += "start_05it_02";
        m_View.SetLayerVisible(kButtons[Button], Path.c_str(), false);
    }
}

/** @brief 0x1404F3880 (read). */
void TitleMenuRootSequence::SetLanguageLayers(void)
{
    for (const LanguageLayer& Layer : kRubyLayers)
    {
        m_View.SetLayerVisible(TitleNode::Title, Layer.m_Layer, Layer.m_Language == m_Language);
    }

    const bool IsJapanese = m_Language == TextLanguage::Japanese;
    m_View.SetLayerVisible(TitleNode::Title, "mark_r", IsJapanese);
    m_View.SetLayerVisible(TitleNode::Title, "mark_tm", !IsJapanese);
}
