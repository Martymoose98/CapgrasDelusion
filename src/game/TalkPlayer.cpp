#include "game/TalkPlayer.h"

#include <algorithm>
#include <array>
#include <utility>

static constexpr int32_t kLastKind = static_cast<int32_t>(TalkWindowKind::ShortChoices7);

size_t GetTalkLineCount(TalkWindowKind Kind) noexcept
{
    static constexpr std::array<size_t, kLastKind + 1> kLines = { 2, 5, 7, 8, 11, 4, 5, 6, 7, 8, 9, 12, 12, 12, 3, 4, 5, 6, 7, 8 };

    return kLines[static_cast<size_t>(Kind)];
}

/** @brief 0x140077F70 or 0x140077F30 (read): either button goes on. */
static bool IsNextPressed(const MenuInput& Input) noexcept
{
    return Input.IsDecidePressed() || Input.IsClicked() || Input.IsCancelPressed();
}

/** @brief A window with choices for as many as there are. 0x1404E0530 (read) does it for the lists that a script makes. */
static bool HasRoomForChoices(TalkWindowKind Kind) noexcept
{
    return (Kind >= TalkWindowKind::Choices3 && Kind <= TalkWindowKind::Choices8) || Kind >= TalkWindowKind::ShortChoices2;
}

void TalkPlayer::SetWindowKind(int32_t Kind) noexcept
{
    if (Kind != 0)
    {
        m_Kind = Kind > 0 && Kind <= kLastKind ? static_cast<TalkWindowKind>(Kind) : TalkWindowKind::Small;
    }
}

// ---- Beginning -------------------------------------------------------------------------------------------------------------------

bool TalkPlayer::Start(int32_t Number)
{
    if (m_Window != Window::Closed)
    {
        m_View.CloseWindow(true);
    }

    if (!StartRecord(Number))
    {
        return false;
    }

    const TalkPage& First = m_Pages.front();
    m_View.HoldGame(true);
    m_View.OpenWindow(m_Kind, HasRoomForChoices(m_Kind) && !First.m_Pieces.back().m_Text.empty());
    m_View.ShowTalker(GetSentence().m_Talker);
    m_View.ShowText({});
    m_Window = Window::Opening;

    return true;
}

/** @brief 0x1404E3130 with 0x1404E1940 (read). */
bool TalkPlayer::StartRecord(int32_t Number)
{
    m_pRecord = m_Texts.Find(Number);
    m_TextBefore.clear();

    if (m_pRecord != nullptr && FindSentence(0) < m_pRecord->m_Sentences.size())
    {
        m_View.ShowTalkers(m_pRecord);
    }

    if (m_pRecord == nullptr || !StartSentence(0))
    {
        m_pRecord = nullptr;
        m_State = State::Over;

        return false;
    }

    m_View.RunCalls(GetSentence().m_StartCalls, GetSentence().m_Speaker);
    m_State = State::Begins;

    return true;
}

/** @brief The first sentence from Index on that is not left out; the number of sentences if there is none. */
size_t TalkPlayer::FindSentence(size_t Index) const noexcept
{
    while (Index < m_pRecord->m_Sentences.size() && m_pRecord->m_Sentences[Index].m_bIsLeftOut)
    {
        ++Index;
    }

    return Index;
}

/** @brief 0x1404E38E0 (read). */
bool TalkPlayer::StartSentence(size_t Index)
{
    Index = FindSentence(Index);

    if (Index >= m_pRecord->m_Sentences.size())
    {
        return false;
    }

    // Only this kind keeps what has been said; nothing looks whether there is room for more.
    const bool KeepsText = m_pRecord->m_Kind == TalkRecord::Kind::Added && Index > 0 && !m_Pages.empty();
    m_TextBefore = KeepsText ? m_TextBefore + m_Pages[m_Page].m_Pieces.back().m_Text + "\n" : std::string();
    m_Sentence = Index;

    const auto Break = [this](const std::string& Text) { return m_View.BreakText(Text); };
    m_Pages = MakeTalkPages(GetSentence().m_Text, GetTalkLineCount(m_Kind), Break);
    m_Page = 0;
    m_Piece = 0;
    m_Seconds = 0.0f;
    m_View.ShowSpeaking(&GetSentence());

    return true;
}

void TalkPlayer::StartPage(size_t Index)
{
    m_Page = Index;
    m_Piece = 0;
    m_Seconds = 0.0f;
    m_State = State::TextComes;
    ShowPiece();
}

void TalkPlayer::ShowPiece(void)
{
    m_View.ShowText(m_TextBefore + GetPiece().m_Text);
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void TalkPlayer::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_Window)
    {
    case Window::Opening: // 0x1404DE3C0
        m_Window = m_View.IsWindowReady() ? Window::Open : m_Window;
        break;

    case Window::Open: // 0x1404DE3F0
        UpdateText(Input, DeltaSeconds);

        // 0x1404E2AB0 (read)
        if (m_bAwaitsVoiceEnd && !(m_Voice && m_View.IsVoicePlaying(m_Voice)))
        {
            m_bAwaitsVoiceEnd = false;
            m_View.OnVoiceEnd();
        }

        m_View.SetWaitIcon(m_State == State::PageRead || m_State == State::Stopped);

        if (m_State == State::Over)
        {
            RunLastCalls();
            m_View.CloseWindow(false);
            m_Window = Window::Closing;
        }

        break;

    case Window::Closing: // 0x1404DE4F0
        if (!m_View.IsWindowOpen())
        {
            EndWindow();
        }

        break;

    default:
        break;
    }
}

void TalkPlayer::UpdateText(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Begins: // 0x1404E0B50
        m_State = State::VoiceAwaited;
        break;

    case State::VoiceAwaited: // 0x1404E0B60: retail loads the voice first, for three seconds at most; ours starts at once
        m_View.ShowTalker(GetSentence().m_Talker);
        m_Voice = !GetSentence().m_Voice.empty() ? m_View.PlayVoice(GetSentence().m_Voice) : SoundHandle();
        m_bAwaitsVoiceEnd = true;
        StartPage(0);
        break;

    case State::TextComes:
        UpdateTextComes(Input, DeltaSeconds);
        break;

    case State::PageRead:
        UpdatePageRead(Input);
        break;

    case State::Stopped:
        UpdateStopped(Input);
        break;

    case State::ChoicesCome:
        UpdateChoicesCome(Input);
        break;

    case State::Choosing:
        UpdateChoosing(Input, DeltaSeconds);
        break;

    default:
        break;
    }
}

/** @brief 0x1404E0C10 (read): the letters of a piece are all there at once, since no file gives them a time of their own. */
void TalkPlayer::UpdateTextComes(const MenuInput& Input, float DeltaSeconds)
{
    const bool GoesOnAlone = m_pRecord->m_Kind == TalkRecord::Kind::ByText;
    m_Seconds += DeltaSeconds;

    // A button takes the waits away, but not in a talk that goes on alone.
    const bool IsWaiting = GetPiece().m_Stop == TalkStop::Time && m_Seconds < GetPiece().m_Seconds;

    if (IsWaiting && (GoesOnAlone || !IsNextPressed(Input)))
    {
        return;
    }

    switch (GetPiece().m_Stop)
    {
    case TalkStop::Time:
        m_Seconds = 0.0f;
        ++m_Piece;
        ShowPiece();
        break;

    case TalkStop::Button:
        m_State = State::Stopped;
        break;

    case TalkStop::Page:
        m_State = State::PageRead;
        break;

    case TalkStop::Choice:
        m_View.ShowChoices(m_Pages[m_Page].m_Choices);
        m_Selection.Reset(static_cast<int32_t>(m_Pages[m_Page].m_Choices.size()), ButtonSelectionController::Orientation::Vertical,
                          kNoChoice);
        m_Marked = kNoChoice;
        m_State = State::ChoicesCome;
        break;
    }

    // 0x1404E3470 (read): neither its pages nor its choices wait for anybody.
    if (GoesOnAlone && (m_State == State::PageRead || m_State == State::ChoicesCome))
    {
        StopVoice();
        EndSentence();
    }
}

/** @brief 0x1404E0E10 (read). */
void TalkPlayer::UpdatePageRead(const MenuInput& Input)
{
    const bool IsVoiceOver = !m_Voice || !m_View.IsVoicePlaying(m_Voice);
    const bool GoesOnAlone = m_pRecord->m_Kind == TalkRecord::Kind::ByVoice && IsVoiceOver;

    if (!GoesOnAlone && !IsNextPressed(Input))
    {
        return;
    }

    StopVoice();

    if (!GoesOnAlone)
    {
        m_View.PlaySe(TalkSound::Next);
    }

    if (m_Page + 1 < m_Pages.size())
    {
        m_TextBefore.clear();
        StartPage(m_Page + 1);

        return;
    }

    EndSentence();
}

/** @brief 0x1404E10F0 (read). */
void TalkPlayer::UpdateStopped(const MenuInput& Input)
{
    if (!IsNextPressed(Input))
    {
        return;
    }

    m_View.PlaySe(TalkSound::Next);
    m_Seconds = 0.0f;
    ++m_Piece;
    ShowPiece();
    m_State = State::TextComes;
}

/** @brief 0x1404E11F0 (read): nothing is marked until the player asks for it, so that the button for the text chooses nothing. */
void TalkPlayer::UpdateChoicesCome(const MenuInput& Input)
{
    const uint8_t Pressed = Input.m_PadUp | Input.m_PadDown | Input.m_PadLeft | Input.m_PadRight | Input.m_StickUp | Input.m_StickDown |
                            Input.m_StickLeft | Input.m_StickRight | Input.m_KeyUp | Input.m_KeyDown | Input.m_KeyLeft | Input.m_KeyRight |
                            Input.m_KeyForward | Input.m_KeyBack | Input.m_KeyWalkLeft | Input.m_KeyWalkRight;
    const int32_t Hovered = Input.m_bHasMouseMoved ? m_View.FindChoiceAt(Input.m_MouseX, Input.m_MouseY) : kNoChoice;

    if (!Input.m_bIsActive || ((Pressed & BUTTON_PRESSED) == 0 && Hovered == kNoChoice))
    {
        return;
    }

    m_Marked = std::max(Hovered, 0);
    m_Selection.SetSelection(m_Marked);
    m_View.SetMarked(m_Marked);
    m_View.PlaySe(TalkSound::Next);
    m_State = State::Choosing;
}

/** @brief 0x1404E1300 (read) with 0x14047D800, which the information windows use too. */
void TalkPlayer::UpdateChoosing(const MenuInput& Input, float DeltaSeconds)
{
    const int32_t Hovered = Input.m_bHasMouseMoved ? m_View.FindChoiceAt(Input.m_MouseX, Input.m_MouseY) : kNoChoice;
    m_Selection.Update(Input, Hovered, DeltaSeconds);

    const int32_t Selected = m_Selection.GetSelection();

    if (Selected != kNoChoice && (Input.IsDecidePressed() || Input.IsStartPressed() || (Input.IsClicked() && Hovered == Selected)))
    {
        m_View.PlaySe(TalkSound::Decide);
        Choose(Selected);

        return;
    }

    if (Selected != m_Marked)
    {
        m_Marked = Selected;
        m_View.SetMarked(Selected);
        m_View.PlaySe(TalkSound::Next);
    }
}

/** @brief What was chosen goes on as another talk, in the same window, or ends this one. */
void TalkPlayer::Choose(int32_t Choice)
{
    const int32_t Talk = m_Pages[m_Page].m_Choices[static_cast<size_t>(Choice)].m_Talk;
    const int32_t Place = m_Pages[m_Page].m_Choices[static_cast<size_t>(Choice)].m_Place;

    if (Place != TalkChoice::kNoPlace)
    {
        m_View.AnswerScript(Place); // 0x1404E1640
    }

    RunEndCalls(m_Texts.Find(Talk) != nullptr);
    StopVoice();
    m_View.ShowChoices({});

    if (!StartRecord(Talk))
    {
        EndText();
        return;
    }

    m_State = State::VoiceAwaited;
}

// ---- Going on --------------------------------------------------------------------------------------------------------------------

/** @brief 0x1404E1AF0 and 0x1404E1AA0 (read): another sentence, or a number behind this one that has any. */
bool TalkPlayer::HasNext(void) const noexcept
{
    if (FindSentence(m_Sentence + 1) < m_pRecord->m_Sentences.size())
    {
        return true;
    }

    const TalkRecord* const pNext = m_Texts.Find(m_pRecord->m_Next);
    const auto IsSaid = [](const TalkSentence& Sentence) { return !Sentence.m_bIsLeftOut; };

    return pNext != nullptr && std::any_of(pNext->m_Sentences.begin(), pNext->m_Sentences.end(), IsSaid);
}

void TalkPlayer::RunEndCalls(bool GoesOn)
{
    if (GoesOn)
    {
        m_View.RunCalls(GetSentence().m_EndCalls, GetSentence().m_Speaker);
        return;
    }

    m_LastCalls = GetSentence().m_EndCalls;
    m_LastSpeaker = GetSentence().m_Speaker;
}

/** @brief 0x1404E1790 (read). */
void TalkPlayer::RunLastCalls(void)
{
    m_View.RunCalls(std::exchange(m_LastCalls, {}), m_LastSpeaker);
}

/** @brief 0x1404E3530 and 0x1404E33E0 (read). */
void TalkPlayer::EndSentence(void)
{
    RunEndCalls(HasNext());

    if (StartSentence(m_Sentence + 1))
    {
        m_View.RunCalls(GetSentence().m_StartCalls, GetSentence().m_Speaker);
        m_State = State::VoiceAwaited;

        return;
    }

    if (StartRecord(m_pRecord->m_Next))
    {
        m_State = State::VoiceAwaited;
        return;
    }

    EndText();
}

void TalkPlayer::EndText(void)
{
    m_View.ShowSpeaking(nullptr);
    m_View.ShowTalkers(nullptr);
    m_pRecord = nullptr;
    m_State = State::Over;
}

void TalkPlayer::StopVoice(void)
{
    m_View.StopVoice(std::exchange(m_Voice, {}));
}

/** @brief 0x1404DF6A0 (read). */
void TalkPlayer::EndWindow(void)
{
    RunLastCalls();
    m_View.HoldGame(false);
    m_Window = Window::Closed;
}

void TalkPlayer::Close(bool IsAtOnce)
{
    if (m_Window == Window::Closed)
    {
        return;
    }

    if (m_pRecord != nullptr)
    {
        RunEndCalls(HasNext());
        StopVoice();
        m_View.ShowChoices({});
        EndText();
    }

    if (IsAtOnce)
    {
        m_View.CloseWindow(true);
        EndWindow();
    }
}

void TalkPlayer::Reset(void)
{
    if (m_Window == Window::Closed)
    {
        return;
    }

    StopVoice();
    m_View.CloseWindow(true);
    m_View.HoldGame(false);
    m_pRecord = nullptr;
    m_LastCalls.clear();
    m_State = State::Over;
    m_Window = Window::Closed;
}
