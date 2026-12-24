#include "game/CTalkWindow.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"
#include "game/RadioWindow.h"
#include "game/ScriptActors.h"
#include "game/ScriptCallbacks.h"
#include "game/TaskSound.h"
#include "game/TextCalls.h"
#include "game/TextTags.h"

CTalkWindow& CTalkWindow::GetInstance(void)
{
    static CTalkWindow s_Instance;

    return s_Instance;
}

// ---- Files -----------------------------------------------------------------------------------------------------------------------

void CTalkWindow::SetFiles(const WindowTalkWidget::Files& Pictures, const tp::res::ResourcePack& Texts, const UiFont& Font,
                           const CTextDataMan& Talkers)
{
    m_pTextPack = &Texts;
    m_pTalkers = &Talkers;
    m_Language = Font.m_Language;
    m_Widget.SetFiles(Pictures, Font);
}

void CTalkWindow::SetStoryPart(char Part)
{
    m_Player.Reset();
    m_Texts.Clear();

    if (m_pTextPack == nullptr)
    {
        return;
    }

    const std::string Name = std::string("talk_") + Part;

    for (const char* const File : { "talk_common", "talk_EX", Name.c_str() })
    {
        m_Texts.Load(*m_pTextPack, File, m_Language);
    }

    capgras::Log("there are %zu talks", m_Texts.GetCount());
}

void CTalkWindow::Finalize(void)
{
    m_Player.Reset();
    m_Texts.Clear();
    m_Widget = {};
    m_pTextPack = nullptr;
    m_pTalkers = nullptr;
}

// ---- Talks -----------------------------------------------------------------------------------------------------------------------

bool CTalkWindow::Start(int32_t Number)
{
    const TalkRecord* const pRecord = m_Texts.Find(Number);
    capgras::Log(pRecord != nullptr ? "talk %d: %zu sentences" : "talk %d is not there", Number,
                 pRecord != nullptr ? pRecord->m_Sentences.size() : 0);

    return m_Player.Start(Number);
}

void CTalkWindow::SetChoiceTitle(int32_t Text)
{
    m_ChoiceTitle = Text;
    m_Choices.clear();
}

void CTalkWindow::AddChoice(int32_t Text, int32_t Value)
{
    static constexpr size_t kMostChoices = 8;

    if (m_Choices.size() < kMostChoices)
    {
        m_Choices.push_back({ Text, Value });
    }
}

bool CTalkWindow::StartChoices(std::function<void(int32_t)> Answer)
{
    static constexpr int32_t kNumber = -2; // ours: no file has it
    static constexpr size_t kFewestChoices = 2;
    static constexpr size_t kMostForAKind = 7;

    const CTextDataMan& Texts = CTextDataMan::GetInstance();
    TalkRecord Record;
    Record.m_Number = kNumber;
    TalkSentence& Sentence = Record.m_Sentences.emplace_back();
    Sentence.m_Text = Texts.Get(m_ChoiceTitle);

    for (size_t Index = 0; Index < m_Choices.size(); ++Index)
    {
        Sentence.m_Text += "\n<SCRIPT=" + std::to_string(Index) + ">" + Texts.Get(m_Choices[Index].m_Text) + "</SCRIPT>";
    }

    if (m_Choices.size() >= kFewestChoices && m_Choices.size() <= kMostForAKind)
    {
        SetWindowKind(static_cast<int32_t>(TalkWindowKind::ShortChoices2) + static_cast<int32_t>(m_Choices.size() - kFewestChoices));
    }

    m_Texts.Put(Record);
    m_Answer = std::move(Answer);

    return Start(kNumber);
}

void CTalkWindow::Update(const MenuInput& Input, float DeltaSeconds)
{
    m_Player.Update(Input, DeltaSeconds);
    m_Widget.Update(DeltaSeconds);
}

TalkRecord::Reach CTalkWindow::GetReach(int32_t Number) const noexcept
{
    const TalkRecord* const pRecord = m_Texts.Find(Number);

    return pRecord != nullptr ? pRecord->m_Reach : TalkRecord::Reach::None;
}

// ---- What the player asks for ----------------------------------------------------------------------------------------------------

/** @brief The event turns other sounds down. */
void CTalkWindow::OpenWindow(TalkWindowKind Kind, bool HasQuestion)
{
    RadioWindow::GetInstance().Close(true); // 0x1404AB100
    m_Widget.Open(Kind, HasQuestion);
    TaskSound::GetInstance().PostGlobalEvent("window_talk_open"); // 0x1403C7E50
}

void CTalkWindow::CloseWindow(bool IsAtOnce)
{
    if (m_Widget.IsOpen())
    {
        m_Widget.Close(IsAtOnce);
        TaskSound::GetInstance().PostGlobalEvent("window_talk_close"); // 0x1403C7E40
    }
}

void CTalkWindow::ShowTalker(int32_t Talker)
{
    m_Widget.SetTalker(m_pTalkers != nullptr && Talker >= 0 ? ExpandTextTags(m_pTalkers->Get(Talker)) : std::string());
}

std::vector<std::string> CTalkWindow::BreakText(const std::string& Text) const
{
    return m_Widget.BreakText(m_Player.GetWindowKind(), Text);
}

void CTalkWindow::PlaySe(TalkSound Sound)
{
    TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound));
}

void CTalkWindow::RunCalls(const std::string& Calls, int32_t Speaker)
{
    RunTextCalls(Calls, Speaker);
}

SoundHandle CTalkWindow::PlayVoice(const std::string& Line)
{
    return CAudioMan::GetInstance().PlayVoice(Line.c_str());
}

void CTalkWindow::StopVoice(SoundHandle Voice)
{
    CAudioMan::GetInstance().Stop(Voice, 0.0f);
}

bool CTalkWindow::IsVoicePlaying(SoundHandle Voice) const
{
    return CAudioMan::GetInstance().IsPlaying(Voice);
}

/** @brief 0x1400D2190 (read): all scripts have a function of that name for it. */
void CTalkWindow::AnswerScript(int32_t Place)
{
    if (Place >= 0 && static_cast<size_t>(Place) < m_Choices.size())
    {
        if (m_Answer)
        {
            m_Answer(m_Choices[static_cast<size_t>(Place)].m_Value);
            return;
        }

        ScriptValues Arguments;
        Arguments.Add(m_Choices[static_cast<size_t>(Place)].m_Value);
        ScriptCallbacks::GetInstance().Request("SelectStringFlex", &Arguments);
    }
}

/** @brief The book that is with the player: it has a number of its own. */
static constexpr int32_t kBook = 1025;

/** @brief Who has a number in a talk; the player stands for the book, too. 0x14014B700 (read). */
static CActor* FindTalkActor(int32_t Number)
{
    static constexpr int32_t kPlayer = -1;

    if (Number == kPlayer || Number == kBook)
    {
        return snow::PlayableManager::GetInstance().GetPlayer();
    }

    return Number != TalkSentence::kNobody ? ScriptActors::GetInstance().FindUnique(Number) : nullptr;
}

/** @brief 0x1404E2EF0, and 0x1404E2E70 for the end (read). */
void CTalkWindow::ShowTalkers(const TalkRecord* pRecord)
{
    const auto TellAll = [this](int32_t Number)
    {
        for (const CActor::Handle& Which : m_Talkers)
        {
            if (CActor* const pActor = CActor::Find(Which))
            {
                pActor->HandleMessage({ Number });
            }
        }
    };

    TellAll(ActorMessage::kTalkEnds);
    m_Talkers.clear();

    if (pRecord == nullptr)
    {
        return;
    }

    for (const TalkSentence& Sentence : pRecord->m_Sentences)
    {
        for (const int32_t Number : { Sentence.m_Speaker, Sentence.m_Listener })
        {
            const CActor* const pActor = FindTalkActor(Number);

            if (pActor != nullptr && std::ranges::find(m_Talkers, pActor->GetHandle()) == m_Talkers.end())
            {
                m_Talkers.push_back(pActor->GetHandle());
            }
        }
    }

    TellAll(ActorMessage::kTalkBegins);
}

/** @brief In 0x1404E2AB0 (read). */
void CTalkWindow::OnVoiceEnd(void)
{
    static constexpr int32_t kMessage = 483; // to the map's script

    if (CActor* const pSpeaker = CActor::Find(m_Speaker))
    {
        pSpeaker->HandleMessage({ ActorMessage::kVoiceEnds });
    }

    ScriptCallbacks::GetInstance().AnnounceMessage(kMessage);
}

/**
 * @brief Tells the two of a sentence that they talk with each other, and the two from before that it is over. Without a sentence nobody
 * talks any more. 0x1404E38E0 and 0x1404E1B60 (read).
 */
void CTalkWindow::ShowSpeaking(const TalkSentence* pSentence)
{
    static constexpr int32_t kOnlyLooks = 1;

    CActor* const pListener = pSentence != nullptr ? FindTalkActor(pSentence->m_Listener) : nullptr;
    CActor* const pSpeaker = pSentence != nullptr ? FindTalkActor(pSentence->m_Speaker) : nullptr;
    CActor* const pOldListener = CActor::Find(m_Listener);
    CActor* const pOldSpeaker = CActor::Find(m_Speaker);

    if (pListener == pOldListener && pSpeaker == pOldSpeaker)
    {
        return;
    }

    if (pOldListener != nullptr && pOldListener != pListener)
    {
        pOldListener->HandleMessage({ ActorMessage::kTalkIsOver, pOldSpeaker, kOnlyLooks });
    }

    if (pOldSpeaker != nullptr && pOldSpeaker != pSpeaker)
    {
        pOldSpeaker->HandleMessage({ ActorMessage::kTalkIsOver, pOldListener });
    }

    if (pListener != nullptr && pListener != pOldListener && pSpeaker != nullptr)
    {
        pListener->HandleMessage({ ActorMessage::kTalksWith, pSpeaker, kOnlyLooks });
    }

    if (pSpeaker != nullptr && (pSpeaker != pOldSpeaker || pListener != pOldListener))
    {
        pSpeaker->HandleMessage({ ActorMessage::kTalksWith, pListener, pSentence->m_Speaker == kBook ? kOnlyLooks : 0 });
    }

    m_Listener = pListener != nullptr ? pListener->GetHandle() : CActor::Handle();
    m_Speaker = pSpeaker != nullptr ? pSpeaker->GetHandle() : CActor::Handle();
}

/** @brief 0x1404DFF00 and 0x1404DF6A0 (read). While any bit of the pause is set, the player's buttons do nothing (0x1406BCB40, read). */
void CTalkWindow::HoldGame(bool IsHeld)
{
    CScriptMan& Scripts = CScriptMan::GetInstance();
    const uint32_t Others = Scripts.GetPause() & ~static_cast<uint32_t>(CScriptMan::Pause_Timers);
    Scripts.SetPause(IsHeld ? Others | CScriptMan::Pause_Timers : Others);
}
