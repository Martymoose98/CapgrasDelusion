#include "game/RadioPlayer.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "game/TextTable.h"
#include "game/TextTags.h"

// ---- What comes next -------------------------------------------------------------------------------------------------------------

/** @brief 0x1400C9610 (read): beside a queue nothing else waits. */
void RadioPlayer::DropWaitingOne(void)
{
    if (!m_Queue.empty() && m_Waiting != RadioRecord::kNone)
    {
        RunAllCalls(m_Texts.Find(std::exchange(m_Waiting, RadioRecord::kNone)), 0);
    }
}

int32_t RadioPlayer::TakeWaiting(void)
{
    DropWaitingOne();

    if (m_Queue.empty())
    {
        return std::exchange(m_Waiting, RadioRecord::kNone);
    }

    const int32_t Number = m_Queue.front();
    m_Queue.pop_front();

    return Number;
}

/** @brief Whether it comes on at once. If not, it is dropped here or put where it waits. */
bool RadioPlayer::MayStart(const RadioRecord& Record)
{
    static constexpr size_t kQueueSize = 8;

    DropWaitingOne();

    const RadioRecord* const pCurrent = m_pRecord != nullptr ? m_pRecord : m_Texts.Find(m_Next);

    if (pCurrent == nullptr)
    {
        return true;
    }

    const bool IsMostImportant = Record.m_Importance == RadioRecord::kMostImportant;

    if (IsMostImportant && pCurrent->m_Importance == RadioRecord::kMostImportant)
    {
        if (m_Queue.size() < kQueueSize)
        {
            m_Queue.push_back(Record.m_Number);
        }

        return false;
    }

    if (IsMostImportant)
    {
        // One that would have come next is lost.
        if (m_pRecord == nullptr)
        {
            RunAllCalls(pCurrent, 0);
            m_Next = RadioRecord::kNone;
        }

        return true;
    }

    if (Record.m_Importance < pCurrent->m_Importance)
    {
        RunAllCalls(&Record, 0);
        return false;
    }

    RunAllCalls(m_Texts.Find(m_Waiting), 0);
    m_Waiting = Record.m_Number;

    return false;
}

void RadioPlayer::Ask(int32_t Number)
{
    const RadioRecord* const pRecord = m_Texts.Find(Number);

    if (pRecord == nullptr || !MayStart(*pRecord))
    {
        return;
    }

    if (m_bIsOpen)
    {
        Drop(true);
        m_View.CloseWindow(true);
    }

    m_bIsOpen = true;

    if (Start(Number))
    {
        m_View.OpenWindow(GetSentence().m_Talker);
    }
}

// ---- Beginning -------------------------------------------------------------------------------------------------------------------

/** @brief 0x1400CA300 (read): numbers that have nothing to say lead to the ones behind them. */
bool RadioPlayer::Start(int32_t Number)
{
    m_Next = RadioRecord::kNone;
    m_ClosesAfterSentence.reset();
    m_pRecord = m_Texts.Find(Number);

    while (m_pRecord != nullptr)
    {
        if (StartSentence(0))
        {
            m_View.RunCalls(GetSentence().m_StartCalls);
            m_State = State::Begins;

            return true;
        }

        m_pRecord = m_pRecord->m_Next > 0 ? m_Texts.Find(m_pRecord->m_Next) : nullptr;
    }

    m_State = State::Idle;

    return false;
}

/**
 * @brief The letters of a text that its time is shared by. Retail takes the tags out before it counts and loses the last letter there
 * (0x1403CD180, read), so that a line of one letter has no share. Kept, for the times to be the same; behind a tag it loses one more.
 */
static size_t CountTimedLetters(std::string_view Text) noexcept
{
    return std::max<size_t>(CountCharacters(Text), 1) - 1;
}

/** @brief 0x1400CA7F0 with 0x1400C97D0 (read): the first sentence from Index on that is not left out. */
bool RadioPlayer::StartSentence(size_t Index)
{
    static constexpr size_t kMostPages = 8;

    const std::vector<RadioSentence>& Sentences = m_pRecord->m_Sentences;

    while (Index < Sentences.size() && Sentences[Index].m_bIsLeftOut)
    {
        ++Index;
    }

    if (Index >= Sentences.size())
    {
        return false;
    }

    m_Sentence = Index;
    m_Voice = {};
    m_bHasVoice = false;
    m_VoiceSeconds = 0.0f;
    m_TextSeconds = 0.0f;
    m_Pages.clear();
    m_Page = 0;

    const std::string Text = ExpandTextTags(Sentences[Index].m_Text);
    std::vector<std::string> Lines = m_View.BreakText(Text);

    if (Lines.size() > 1)
    {
        // As if every break had taken a space, which it has not in Japanese and Chinese.
        m_LetterCount = std::max<size_t>(CountTimedLetters(Text) + 1, Lines.size() + 1) - Lines.size();
        Lines.resize(std::min(Lines.size(), kMostPages));

        for (std::string& Line : Lines)
        {
            m_Pages.push_back({ std::move(Line), 0.0f });
        }

        m_Pages.back().m_Seconds = m_bIsTranslated ? 0.0f : Sentences[Index].m_Seconds;
    }

    m_View.ShowText(Sentences[Index].m_Talker, m_Pages.empty() ? Text : m_Pages.front().m_Text);

    return true;
}

/** @brief 0x1400CAAE0 (read): each line stays for its share of the letters. */
void RadioPlayer::SharePageSeconds(void)
{
    static constexpr float kLeastTranslated = 1.0f;

    const float Duration = m_View.GetVoiceDuration(m_Voice);

    for (Page& Line : m_Pages)
    {
        const float Seconds = static_cast<float>(CountTimedLetters(Line.m_Text)) * Duration / static_cast<float>(m_LetterCount);
        Line.m_Seconds += m_bIsTranslated ? std::max(Seconds, kLeastTranslated) : Seconds;
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void RadioPlayer::Update(float DeltaSeconds)
{
    if (!m_bIsOpen)
    {
        StartWaiting();
        return;
    }

    switch (m_State)
    {
    case State::Begins: // 0x1400C8F00
        m_VoiceSeconds = 0.0f;
        m_TextSeconds += DeltaSeconds;
        m_State = State::VoiceAwaited;
        break;
    case State::VoiceAwaited:
        UpdateVoiceAwaited(DeltaSeconds);
        break;
    case State::TextComes:
        UpdateTextComes(DeltaSeconds);
        break;
    case State::ByTime:
        UpdateByTime(DeltaSeconds);
        break;
    case State::ByVoice:
        UpdateByVoice(DeltaSeconds);
        break;
    default:
        break;
    }

    if (m_State != State::Idle)
    {
        return;
    }

    if (m_View.IsWindowOpen())
    {
        // Once: while it closes it is not ready any more (0x1404AABEE, read).
        if (m_View.IsWindowReady())
        {
            m_View.CloseWindow(false);
        }

        return;
    }

    // Between two numbers the window closes and opens again.
    m_bIsOpen = m_Next >= 0;

    if (m_bIsOpen && Start(m_Next))
    {
        m_View.OpenWindow(GetSentence().m_Talker);
    }
}

/** @brief 0x1404AAA00 with 0x1400C9570 (read): what still waits when nothing has been on for a moment. */
void RadioPlayer::StartWaiting(void)
{
    static constexpr int32_t kIdleFrames = 12;

    m_IdleFrames = !m_View.IsWindowOpen() ? m_IdleFrames + 1 : 0;

    if (m_IdleFrames < kIdleFrames)
    {
        return;
    }

    m_IdleFrames = 0;
    const int32_t Number = m_Next >= 0 ? std::exchange(m_Next, RadioRecord::kNone) : TakeWaiting();

    if (Number >= 0 && Start(Number))
    {
        m_bIsOpen = true;
        m_View.OpenWindow(GetSentence().m_Talker);
    }
}

/** @brief At the end of a sentence, if somebody has asked for that. */
void RadioPlayer::CloseAsAsked(void)
{
    if (*m_ClosesAfterSentence)
    {
        CloseAll();
        return;
    }

    Drop(true);
    Start(TakeWaiting());
}

/**
 * @brief 0x1400C8F20 (read). Retail loads the voice first, and starts it when it is there or after three seconds; ours starts it at once
 * and waits until the engine has it, which is a frame or two.
 */
void RadioPlayer::UpdateVoiceAwaited(float DeltaSeconds)
{
    static constexpr float kLongestWait = 3.0f;

    if (m_ClosesAfterSentence)
    {
        CloseAsAsked();
        return;
    }

    if (!m_Voice && m_VoiceSeconds == 0.0f && !GetSentence().m_Voice.empty())
    {
        m_Voice = m_View.PlayVoice(GetSentence().m_Voice);
    }

    m_VoiceSeconds += DeltaSeconds;
    m_TextSeconds += DeltaSeconds;

    if (!m_Voice || m_View.GetVoiceDuration(m_Voice) > 0.0f || !m_View.IsVoicePlaying(m_Voice) || m_VoiceSeconds >= kLongestWait)
    {
        m_bHasVoice = static_cast<bool>(m_Voice);
        SharePageSeconds();
        m_State = State::TextComes;
    }
}

/** @brief 0x1400C9000 and 0x1400CB760 (read). */
void RadioPlayer::UpdateTextComes(float DeltaSeconds)
{
    m_TextSeconds += DeltaSeconds;

    if (m_TextSeconds < kTextSeconds)
    {
        return;
    }

    m_Seconds = 0.0f;
    m_State = m_bHasVoice && m_Pages.empty() && GetSentence().m_bLastsAsVoice ? State::ByVoice : State::ByTime;
}

/** @brief 0x1400CA090 (read). */
float RadioPlayer::GetSentenceSeconds(void) const
{
    const RadioSentence& Sentence = GetSentence();

    if (!m_Pages.empty())
    {
        return m_Pages[m_Page].m_Seconds;
    }

    return Sentence.m_Seconds + (Sentence.m_bLastsAsVoice && !m_bHasVoice ? m_View.GetVoiceDuration(m_Voice) : 0.0f);
}

/** @brief 0x1400C9080 (read). */
void RadioPlayer::UpdateByTime(float DeltaSeconds)
{
    m_Seconds += DeltaSeconds;

    const bool IsLastPage = m_Page + 1 >= m_Pages.size();

    if (m_Seconds < GetSentenceSeconds() || (!m_Pages.empty() && IsLastPage && IsVoicePlaying()))
    {
        return;
    }

    EndPage();
}

/** @brief 0x1400C91A0 (read): the seconds count from the end of the voice. */
void RadioPlayer::UpdateByVoice(float DeltaSeconds)
{
    if (IsVoicePlaying())
    {
        return;
    }

    m_Seconds += DeltaSeconds;

    if (m_Seconds < GetSentenceSeconds())
    {
        return;
    }

    m_ClosesAfterSentence ? CloseAsAsked() : EndPage();
}

void RadioPlayer::EndPage(void)
{
    if (m_Page + 1 < m_Pages.size())
    {
        ++m_Page;
        m_TextSeconds = 0.0f;
        m_View.ShowText(GetSentence().m_Talker, m_Pages[m_Page].m_Text);
        m_State = State::TextComes;

        return;
    }

    EndSentence();
}

/** @brief 0x1400C9E00 and 0x1400CA220 (read). */
void RadioPlayer::EndSentence(void)
{
    m_View.StopVoice(m_Voice);
    m_View.RunCalls(GetSentence().m_EndCalls);

    // What waits does not wait for the rest.
    if (m_Waiting != RadioRecord::kNone)
    {
        ++m_Sentence;
        Drop(false);
        Start(TakeWaiting());

        return;
    }

    if (StartSentence(m_Sentence + 1))
    {
        m_View.RunCalls(GetSentence().m_StartCalls);
        m_State = State::VoiceAwaited;

        return;
    }

    EndRecord();
}

/** @brief 0x1400C9CD0 (read). */
void RadioPlayer::EndRecord(void)
{
    m_Next = m_pRecord->m_Next != RadioRecord::kNone ? m_pRecord->m_Next : TakeWaiting();
    m_pRecord = nullptr;
    m_Voice = {};
    m_State = State::Idle;
}

// ---- Ending ----------------------------------------------------------------------------------------------------------------------

/** @brief 0x1400C9380 (read), also those of the numbers behind it. */
void RadioPlayer::RunAllCalls(const RadioRecord* pRecord, size_t FirstSentence)
{
    static constexpr int32_t kLongestChain = 64; // ours, for a file that leads back to itself

    for (int32_t Count = 0; pRecord != nullptr && Count < kLongestChain; ++Count)
    {
        for (size_t Index = FirstSentence; Index < pRecord->m_Sentences.size(); ++Index)
        {
            m_View.RunCalls(pRecord->m_Sentences[Index].m_StartCalls);
            m_View.RunCalls(pRecord->m_Sentences[Index].m_EndCalls);
        }

        FirstSentence = 0;
        pRecord = m_Texts.Find(pRecord->m_Next);
    }
}

void RadioPlayer::Drop(bool RunsEndCalls)
{
    if (m_pRecord == nullptr)
    {
        return;
    }

    if (RunsEndCalls)
    {
        m_View.StopVoice(m_Voice);
        m_View.RunCalls(GetSentence().m_EndCalls);
        ++m_Sentence;
    }

    RunAllCalls(std::exchange(m_pRecord, nullptr), m_Sentence);
    m_Voice = {};
    m_State = State::Idle;
}

void RadioPlayer::Close(bool IsAtOnce)
{
    if (!m_bIsOpen)
    {
        return;
    }

    m_ClosesAfterSentence.reset();
    Drop(true);
    m_View.CloseWindow(IsAtOnce);
    m_bIsOpen = !IsAtOnce;
}

/** @brief All that waits is taken as said. */
void RadioPlayer::DropAllWaiting(void)
{
    for (const int32_t Number : std::exchange(m_Queue, {}))
    {
        RunAllCalls(m_Texts.Find(Number), 0);
    }

    RunAllCalls(m_Texts.Find(std::exchange(m_Waiting, RadioRecord::kNone)), 0);
}

void RadioPlayer::CloseAll(void)
{
    m_ClosesAfterSentence.reset();
    DropAllWaiting();
    Drop(true);
    m_Next = RadioRecord::kNone;
}

void RadioPlayer::CloseAfterSentence(bool IsAll)
{
    if (!m_bIsOpen)
    {
        return;
    }

    m_ClosesAfterSentence = IsAll;

    if (IsAll)
    {
        DropAllWaiting();
    }
}

void RadioPlayer::Reset(void)
{
    m_View.StopVoice(m_Voice);
    m_View.CloseWindow(true);
    m_State = State::Idle;
    m_pRecord = nullptr;
    m_Next = RadioRecord::kNone;
    m_Voice = {};
    m_Queue.clear();
    m_Waiting = RadioRecord::kNone;
    m_ClosesAfterSentence.reset();
    m_bIsOpen = false;
}
