#include "game/SkipMan.h"

#include <utility>

#include "game/CCaptionText.h"
#include "game/CEventMan.h"
#include "game/InputManager.h"
#include "game/MapInfoWindow.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"

SkipMan& SkipMan::GetInstance(void)
{
    static SkipMan s_Instance;

    return s_Instance;
}

EventCaptionBoardWidget& SkipMan::GetBoard(void) const
{
    return m_pBoard != nullptr ? *m_pBoard : ScriptCaptions::GetInstance().GetBoard();
}

void SkipMan::HideNote(void)
{
    m_NoteSeconds = kNoNote;
    m_NoteText = kNoText;
    GetBoard().HideSkipNote();
}

void SkipMan::Reset(void)
{
    m_bIsActive = false;
    m_bIsWanted = false;
    HideNote();
}

void SkipMan::Begin(void)
{
    m_bIsActive = true;
    m_bIsWanted = false;
    m_NoteSeconds = kNoNote;
}

void SkipMan::BeginForScript(std::function<void(void)> OnSkip)
{
    if (OnSkip)
    {
        m_OnSkip = std::move(OnSkip);
        Begin();
    }
}

void SkipMan::EndForScript(void)
{
    m_OnSkip = nullptr;
    Reset();
}

void SkipMan::ShowNote(void)
{
    static constexpr int32_t kHowToSkip = 11202000;
    static constexpr float kNoteSeconds = 4.0f;

    EventCaptionBoardWidget& Board = GetBoard();
    m_NoteText = m_bIsAllowed ? kHowToSkip : m_RefusalText;
    m_NoteSeconds = kNoteSeconds;
    m_bIsNoteForPad = InputManager::GetInstance().IsPadInUse();

    if (m_NoteText != kNoText)
    {
        Board.SetSkipText(ExpandTextTags(CTextDataMan::GetInstance().Get(m_NoteText)));
        Board.PlaySkipNote(m_NoteText == kHowToSkip ? "show" : "show02");
    }
}

void SkipMan::Update(float DeltaSeconds, const SkipInput& Input)
{
    static constexpr float kListensBelow = 3.8f; // 0x140B8DFF4: the note is there for a fifth of a second

    const CEventMan& Scenes = CEventMan::GetInstance();

    if (!m_bIsActive && Scenes.IsRunning() && !Scenes.HasBeenSkipped())
    {
        Begin();
    }

    // Retail does not listen either while something at 0x141220540 is busy, which the title asks for too; it has not been read.
    if (!m_bIsActive || m_bIsWanted || MapInfoWindow::GetInstance().IsOpen())
    {
        return;
    }

    // The text names a button or a key, whatever the player has in their hands. 0x1400CE970 (read).
    if (m_NoteText != kNoText && m_bIsNoteForPad != InputManager::GetInstance().IsPadInUse())
    {
        m_bIsNoteForPad = !m_bIsNoteForPad;
        GetBoard().SetSkipText(ExpandTextTags(CTextDataMan::GetInstance().Get(m_NoteText)));
    }

    if (m_NoteSeconds < 0.0f)
    {
        if (Input.m_bHasAny)
        {
            ShowNote();
        }

        return;
    }

    m_NoteSeconds -= DeltaSeconds;

    if (m_NoteSeconds <= 0.0f)
    {
        HideNote();
    }

    if (m_NoteSeconds < kListensBelow && Input.m_bSkips && m_bIsAllowed)
    {
        HideNote();
        m_bIsWanted = true;

        if (const std::function<void(void)> OnSkip = std::exchange(m_OnSkip, nullptr))
        {
            Reset();
            OnSkip();
        }
    }
}
