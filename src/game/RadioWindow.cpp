#include "game/RadioWindow.h"

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/TaskSound.h"
#include "game/TextCalls.h"
#include "game/TextTags.h"

RadioWindow& RadioWindow::GetInstance(void)
{
    static RadioWindow s_Instance;

    return s_Instance;
}

// ---- Files -----------------------------------------------------------------------------------------------------------------------

void RadioWindow::SetFiles(const tp::res::ResourcePack& Picture, const tp::res::ResourcePack& Texts, const UiFont& Font,
                           const CTextDataMan& Talkers)
{
    m_pTextPack = &Texts;
    m_pTalkers = &Talkers;
    m_Language = Font.m_Language;
    m_Widget.SetFiles(Picture, Font);
    m_Player.SetTranslated(Font.m_Language != TextLanguage::Japanese && Font.m_Language != TextLanguage::English);
}

void RadioWindow::SetStoryPart(char Part)
{
    m_Player.Reset();
    m_Texts.Clear();

    if (m_pTextPack == nullptr)
    {
        return;
    }

    const std::string Name = std::string("radio_") + Part;

    for (const char* File : { Name.c_str(), "radio_EX", "radio_book_playful" })
    {
        m_Texts.Load(*m_pTextPack, File, m_Language);
    }

    capgras::Log("the radio has %zu numbers", m_Texts.GetCount());
}

void RadioWindow::Finalize(void)
{
    m_Player.Reset();
    m_Texts.Clear();
    m_Widget = {};
    m_pTextPack = nullptr;
    m_pTalkers = nullptr;
}

// ---- What the player asks for ----------------------------------------------------------------------------------------------------

void RadioWindow::Set(int32_t Number)
{
    const RadioRecord* const pRecord = m_Texts.Find(Number);
    capgras::Log(pRecord != nullptr ? "radio %d: %zu sentences" : "radio %d is not there", Number,
                 pRecord != nullptr ? pRecord->m_Sentences.size() : 0);
    m_Player.Ask(Number);
}

void RadioWindow::Update(float DeltaSeconds)
{
    m_Player.Update(DeltaSeconds);
    m_Widget.SetMessageOpacity(m_Player.GetTextOpacity());
    m_Widget.Update(DeltaSeconds);
}

/** @brief 0x1404A9CA0 (read). The event turns other sounds down. */
void RadioWindow::OpenWindow(int32_t)
{
    m_Widget.SetShown(true);
    m_Widget.Open();
    TaskSound::GetInstance().PostGlobalEvent("window_radio_open"); // 0x1403C7E10
}

void RadioWindow::CloseWindow(bool IsAtOnce)
{
    if (!m_Widget.IsOpen())
    {
        return;
    }

    m_Widget.Close(IsAtOnce);
    TaskSound::GetInstance().PostGlobalEvent("window_radio_close"); // 0x1403C7E00
}

void RadioWindow::ShowText(int32_t Talker, const std::string& Text)
{
    m_Widget.SetTexts(m_pTalkers != nullptr && Talker >= 0 ? ExpandTextTags(m_pTalkers->Get(Talker)) : std::string(), Text);
}

std::vector<std::string> RadioWindow::BreakText(const std::string& Text) const
{
    return m_Widget.BreakText(Text);
}

void RadioWindow::RunCalls(const std::string& Calls)
{
    RunTextCalls(Calls);
}

SoundHandle RadioWindow::PlayVoice(const std::string& Line)
{
    return CAudioMan::GetInstance().PlayVoice(Line.c_str());
}

void RadioWindow::StopVoice(SoundHandle Voice)
{
    CAudioMan::GetInstance().Stop(Voice, 0.0f);
}

bool RadioWindow::IsVoicePlaying(SoundHandle Voice) const
{
    return CAudioMan::GetInstance().IsPlaying(Voice);
}

float RadioWindow::GetVoiceDuration(SoundHandle Voice) const
{
    return CAudioMan::GetInstance().GetDuration(Voice);
}
