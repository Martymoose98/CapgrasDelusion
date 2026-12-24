#include "game/MapInfoWindow.h"

#include "capgras/Log.h"
#include "game/CScriptMan.h"
#include "game/TaskSound.h"
#include "game/TextCalls.h"

MapInfoWindow& MapInfoWindow::GetInstance(void)
{
    static MapInfoWindow s_Instance;

    return s_Instance;
}

MapInfoWindow::MapInfoWindow(void)
    : m_Widget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }), m_Window(m_Widget)
{
}

void MapInfoWindow::SetFiles(const WindowInfoWidget::Files& Pictures, const tp::res::ResourcePack& Texts, TextLanguage Language)
{
    m_Widget.SetFiles(Pictures);
    m_Texts.Load(Texts, Language);
}

void MapInfoWindow::Finalize(void)
{
    Close();
    m_Texts = {};
}

// ---- Opening and closing ---------------------------------------------------------------------------------------------------------

bool MapInfoWindow::Open(int32_t Number, std::span<const int32_t> Parameters)
{
    static constexpr uint32_t kPauseBits = 0xBF; // 0x14045F640: the scripts are among them

    if (!Parameters.empty())
    {
        m_Parameters.assign(Parameters.begin(), Parameters.end());
    }

    const std::optional<InfoWindowText> Text = m_Texts.Find(static_cast<uint32_t>(Number), m_Parameters);
    capgras::Log(Text ? "information window %d" : "information window %d is not there", Number);
    CScriptMan& Scripts = CScriptMan::GetInstance();

    if (!m_bIsHeld)
    {
        m_PauseBefore = Scripts.GetPause();
    }

    if (!Text)
    {
        Release();
        return false;
    }

    m_Shown = *Text;
    m_bIsAnswered = false;
    m_Next = m_Shown.m_Choices.empty() ? m_Shown.m_Next : InfoWindowChoice::kEnds; // 0x140460980; else the choice says it
    m_bIsHeld = true;
    Scripts.SetPause(m_PauseBefore | kPauseBits);
    RunTextCalls(m_Shown.m_StartCalls);
    m_Window.Open(m_Shown);

    return true;
}

void MapInfoWindow::AddParameter(int32_t Value)
{
    static constexpr size_t kMost = 16;

    if (m_Parameters.size() < kMost)
    {
        m_Parameters.push_back(Value);
    }
}

bool MapInfoWindow::OpenWithSound(int32_t Number, std::span<const int32_t> Parameters, uint32_t Sound)
{
    const bool IsThere = Open(Number, Parameters);
    TaskSound::GetInstance().PlaySe(Sound);

    return IsThere;
}

void MapInfoWindow::Release(void)
{
    if (m_bIsHeld)
    {
        CScriptMan::GetInstance().SetPause(m_PauseBefore);
        m_bIsHeld = false;
    }
}

void MapInfoWindow::Close(void)
{
    if (!m_bIsHeld)
    {
        return;
    }

    if (!m_bIsAnswered)
    {
        RunTextCalls(m_Shown.m_EndCalls);
    }

    m_Window.Reset();
    Release();
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

/** @brief 0x14045FF10 (read): first the calls of what was chosen, then those of the text. */
void MapInfoWindow::Answer(void)
{
    const int32_t Choice = m_Window.GetChoice();
    m_bIsAnswered = true;

    if (Choice >= 0 && static_cast<size_t>(Choice) < m_Shown.m_Results.size())
    {
        RunTextCalls(m_Shown.m_Results[static_cast<size_t>(Choice)].m_Calls);
        m_Next = m_Shown.m_Results[static_cast<size_t>(Choice)].m_Next;
    }

    RunTextCalls(m_Shown.m_EndCalls);
}

void MapInfoWindow::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (!m_bIsHeld)
    {
        return;
    }

    m_Window.Update(Input, DeltaSeconds);

    if (!m_bIsAnswered && (m_Window.GetChoice() != InfoWindow::kNoChoice || !m_Window.IsOpen()))
    {
        Answer();
    }

    if (!m_Window.IsOpen())
    {
        m_Next >= 0 ? static_cast<void>(Open(m_Next)) : Release();
    }

    if (m_Widget.GetRoot() != nullptr)
    {
        m_Widget.GetRoot()->UpdateTree(DeltaSeconds);
    }
}
