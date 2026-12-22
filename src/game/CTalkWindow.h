#pragma once

#include <string>
#include <vector>

#include "game/TalkPlayer.h"
#include "game/TalkTexts.h"
#include "game/TextDataMan.h"
#include "game/WindowTalkWidget.h"

/** @brief The talks: texts, voices, pictures and what they do to the rest. Class name from RTTI; the object is at 0x144C56970. */
class CTalkWindow final : private TalkView
{
public:
    static CTalkWindow& GetInstance(void);

    /** @brief The PACKs must stay until Finalize. */
    void SetFiles(const WindowTalkWidget::Files& Pictures, const tp::res::ResourcePack& Texts, const UiFont& Font,
                  const CTextDataMan& Talkers);

    /** @brief The texts of a part of the story: A or B, and what all maps share. What is said ends without a word. */
    void SetStoryPart(char Part);
    void Finalize(void);

    /** @brief Ours, for a test without the game's files. */
    void ReadTexts(std::string_view Rows) { m_Texts.Read(Rows); }

    /** @brief _SetTalk (0x140702040) and _StartTalk (0x14070AC40). The radio ends. */
    bool Start(int32_t Number);
    void SetWindowKind(int32_t Kind) noexcept { m_Player.SetWindowKind(Kind); }
    bool IsOpen(void) const noexcept { return m_Player.IsOpen(); }
    void Close(bool IsAtOnce) { m_Player.Close(IsAtOnce); }
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief From how far away somebody with this talk can be spoken to. 0x1404DFAC0 (read). */
    TalkRecord::Reach GetReach(int32_t Number) const noexcept;

    /** @brief The picture, or null. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Widget.GetRoot(); }

private:
    CTalkWindow(void) : m_Player(*this, m_Texts) {}

    void OpenWindow(TalkWindowKind Kind, bool HasQuestion) override;
    void CloseWindow(bool IsAtOnce) override;
    bool IsWindowReady(void) const override { return m_Widget.IsReady(); }
    bool IsWindowOpen(void) const override { return m_Widget.IsOpen(); }
    void ShowTalker(int32_t Talker) override;
    void ShowText(const std::string& Text) override { m_Widget.SetText(Text); }
    std::vector<std::string> BreakText(const std::string& Text) const override;
    void SetWaitIcon(bool IsShown) override { m_Widget.SetWaitIcon(IsShown); }
    void ShowChoices(const std::vector<TalkChoice>& Choices) override { m_Widget.SetChoices(Choices); }
    void SetMarked(int32_t Choice) override { m_Widget.SetMarked(Choice); }
    int32_t FindChoiceAt(float X, float Y) const override { return m_Widget.FindChoiceAt(X, Y); }
    void PlaySe(TalkSound Sound) override;
    void RunCalls(const std::string& Calls, int32_t Speaker) override;
    SoundHandle PlayVoice(const std::string& Line) override;
    void StopVoice(SoundHandle Voice) override;
    bool IsVoicePlaying(SoundHandle Voice) const override;
    void ShowSpeaking(const TalkSentence* pSentence) override;
    void HoldGame(bool IsHeld) override;

    const tp::res::ResourcePack* m_pTextPack = nullptr;
    const CTextDataMan* m_pTalkers = nullptr;
    TextLanguage m_Language = TextLanguage::English;
    TalkTexts m_Texts;
    WindowTalkWidget m_Widget;
    TalkPlayer m_Player;
};
