#include "game/CCaptionText.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/SystemSettings.h"
#include "game/TaskSound.h"
#include "game/TextTags.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

// ---- The clock -------------------------------------------------------------------------------------------------------------------

bool CCaptionText::Start(int32_t Number)
{
    return Start(m_Texts.Find(Number));
}

bool CCaptionText::Start(const CaptionRecord* pRecord)
{
    Close(true);
    m_pRecord = pRecord;
    m_Seconds = 0.0f;
    StartSentence(0);

    return m_pRecord != nullptr;
}

/** @brief The first sentence from Index on that is not left out. 0x1400BA9D0 (read). Behind the last one the caption is over. */
void CCaptionText::StartSentence(size_t Index)
{
    m_bIsOpen = false;
    m_bIsClosing = false;

    while (m_pRecord != nullptr && Index < m_pRecord->m_Sentences.size() && m_pRecord->m_Sentences[Index].m_bIsLeftOut)
    {
        ++Index;
    }

    m_Sentence = Index;

    if (m_pRecord != nullptr && Index >= m_pRecord->m_Sentences.size())
    {
        m_pRecord = nullptr;
    }
}

void CCaptionText::Update(float DeltaSeconds)
{
    if (m_pRecord == nullptr)
    {
        return;
    }

    m_Seconds += DeltaSeconds;

    const CaptionSentence& Sentence = m_pRecord->m_Sentences[m_Sentence];
    const float End = Sentence.m_Ends[m_Voices];

    if (m_Seconds < Sentence.m_Starts[m_Voices])
    {
        return;
    }

    if (!m_bIsOpen)
    {
        m_bIsOpen = true;
        m_View.OpenCaption(Sentence.m_Place, Sentence.m_Text);
    }

    if (m_Seconds >= End && !m_bIsClosing)
    {
        m_bIsClosing = true;
        m_View.CloseCaption(false);
    }

    // The next one begins with its own time, which counts from the beginning of the caption too.
    if (m_Seconds >= End + Sentence.m_FadeOut)
    {
        m_View.EndCaption();
        StartSentence(m_Sentence + 1);
    }
}

void CCaptionText::SkipTo(float Seconds)
{
    m_Seconds = Seconds;

    while (m_pRecord != nullptr)
    {
        const CaptionSentence& Sentence = m_pRecord->m_Sentences[m_Sentence];

        if (Sentence.m_Ends[m_Voices] + Sentence.m_FadeOut > Seconds)
        {
            break;
        }

        StartSentence(m_Sentence + 1);
    }
}

void CCaptionText::Close(bool IsAtOnce)
{
    if (m_pRecord != nullptr || IsAtOnce)
    {
        m_View.CloseCaption(IsAtOnce);
    }

    m_pRecord = nullptr;
}

// ---- The picture -----------------------------------------------------------------------------------------------------------------

void CaptionWidget::SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept
{
    m_pPack = &Pack;
    m_Font = Font;
}

/** @brief 0x1400BA190 (read): one line has another composition than several, and only some have the stroke below it. */
void CaptionWidget::Open(CaptionSentence::Place Place, const std::string& Text)
{
    using Kind = CaptionSentence::Place;

    const bool HasLine = Place == Kind::BlackLine || Place == Kind::WhiteLine;
    const bool IsWhite = Place == Kind::White || Place == Kind::WhiteLine;
    const bool IsSingle = HasLine || std::count(Text.begin(), Text.end(), '\n') == 0;
    const std::string Name = std::string(IsSingle ? "caption_a" : "caption_b") + (IsWhite ? "_w" : "");

    m_Root = m_pPack != nullptr ? CompositionNode::Create(*m_pPack, "caption.tanda", Name.c_str()) : nullptr;

    if (!m_Root)
    {
        return;
    }

    if (NodeBase* const pLine = m_Root->Find("line"))
    {
        pLine->SetVisible(HasLine);
    }

    m_Font.SetText(*m_Root, "txt", Text);
    m_Root->PlayMarker("open");
}

void CaptionWidget::Close(bool IsAtOnce)
{
    if (IsAtOnce)
    {
        m_Root.reset();
    }
    else if (m_Root)
    {
        m_Root->PlayMarker("close");
    }
}

void CaptionWidget::Update(float DeltaSeconds)
{
    if (!m_Root)
    {
        return;
    }

    m_Root->UpdateTree(DeltaSeconds);

    if (m_Root->IsAtMarker("hide"))
    {
        m_Root.reset();
    }
}

// ---- Both ------------------------------------------------------------------------------------------------------------------------

ScriptCaptions& ScriptCaptions::GetInstance(void)
{
    static ScriptCaptions s_Instance;

    return s_Instance;
}

void ScriptCaptions::SetFiles(const tp::res::ResourcePack& Picture, const tp::res::ResourcePack& Board, const tp::res::ResourcePack& Texts,
                              const UiFont& Font)
{
    m_Widget.SetFiles(Picture, Font);
    m_Board.SetFiles(Board, Font);
    m_Texts.Load(Texts, "caption_script", Font.m_Language);
    m_pTextPack = &Texts;
    m_Language = Font.m_Language;
}

void ScriptCaptions::Finalize(void)
{
    CloseAll();
    m_Texts.Clear();
    m_SceneTexts.Clear();
    m_pTextPack = nullptr;
    m_Widget = {};
    m_Board = {};
}

bool ScriptCaptions::NeedsBoard(int32_t Number) const
{
    const CaptionRecord* const pRecord = m_Texts.Find(Number);

    return pRecord != nullptr && !pRecord->m_Sentences.empty() &&
           pRecord->m_Sentences.front().m_Place == CaptionSentence::Place::Board;
}

void ScriptCaptions::Start(int32_t Number)
{
    m_Clock.SetVoices(TaskSound::GetInstance().HasEnglishVoices() ? 1 : 0);
    const bool IsThere = m_Clock.Start(Number);
    capgras::Log(IsThere ? "caption %d" : "caption %d is not there", Number);
}

void ScriptCaptions::StartScene(const std::string& Name)
{
    m_SceneClock.Close(false);
    m_SceneTexts.Clear();

    if (m_pTextPack != nullptr)
    {
        m_SceneTexts.Load(*m_pTextPack, Name.c_str(), m_Language);
    }

    m_SceneClock.SetVoices(TaskSound::GetInstance().HasEnglishVoices() ? 1 : 0);
    m_SceneClock.Start(m_SceneTexts.GetFirst());
}

void ScriptCaptions::CloseAll(void)
{
    m_Clock.Close(true);
    m_SceneClock.Close(true);
}

void ScriptCaptions::Update(float DeltaSeconds)
{
    m_Clock.Update(DeltaSeconds);
    m_Widget.Update(DeltaSeconds);
    m_Board.Update(DeltaSeconds);
}

void ScriptCaptions::CloseCaption(bool IsAtOnce)
{
    m_Widget.Close(IsAtOnce);

    if (IsAtOnce)
    {
        m_Board.SetText("");
    }
}

void ScriptCaptions::OpenCaption(CaptionSentence::Place Place, const std::string& Text)
{
    if (Place == CaptionSentence::Place::Board)
    {
        // 0x1411FDFFC (read).
        if (SystemSettings::GetInstance().HasSubtitles())
        {
            m_Board.SetText(ExpandTextTags(Text));
        }

        return;
    }

    m_Widget.Open(Place, ExpandTextTags(Text));
}
