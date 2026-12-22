#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "game/RadioPlayer.h"
#include "game/RadioTexts.h"
#include "game/TextDataMan.h"
#include "game/WindowRadioWidget.h"

/**
 * @brief What people say while the game goes on: the texts, their order, the voices and the picture together. Retail's object is at
 * 0x144B872F0 and has no class name in the type information.
 */
class RadioWindow final : private RadioView
{
public:
    static RadioWindow& GetInstance(void);

    /** @brief The pictures and the names of the speakers. The PACKs must stay until Finalize. */
    void SetFiles(const tp::res::ResourcePack& Picture, const tp::res::ResourcePack& Texts, const UiFont& Font,
                  const CTextDataMan& Talkers);

    /** @brief The texts of a part of the story: A or B, and what is new in this version. What is on ends without a word. */
    void SetStoryPart(char Part);
    void Finalize(void);

    /** @brief Ours, for a test without the game's files. */
    void ReadTexts(std::string_view Rows) { m_Texts.Read(Rows); }

    /** @brief Asks for a number; importance decides when it comes. _SetRadio (0x140700F00) and others. */
    void Set(int32_t Number);
    bool IsOpen(void) const noexcept { return m_Player.IsOpen(); }
    void Close(bool IsAtOnce) { m_Player.Close(IsAtOnce); }
    void CloseAll(void) { m_Player.CloseAll(); }
    void CloseAfterSentence(bool IsAll) { m_Player.CloseAfterSentence(IsAll); }

    /** @brief The voice goes on without the picture, until the next number. 0x1404AB0B0 (read). */
    void Hide(void) noexcept { m_Widget.SetShown(false); }

    /**
     * @brief Whether it ends in an event of the script. 0x1404AB0A0 and 0x1400CCAA0 (read): the player's +0x6B784 tells of one. What sets
     * that was not read, and ours has no such state yet.
     */
    void SetEndsInEvents(bool Ends) noexcept { m_bEndsInEvents = Ends; }
    bool EndsInEvents(void) const noexcept { return m_bEndsInEvents; }

    /** @brief One frame, unless a talk or a window is open or the game stands still. */
    void Update(float DeltaSeconds);

    /** @brief The picture, or null. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Widget.GetRoot(); }

private:
    RadioWindow(void) : m_Player(*this, m_Texts) {}

    void OpenWindow(int32_t Talker) override;
    void CloseWindow(bool IsAtOnce) override;
    bool IsWindowOpen(void) const override { return m_Widget.IsOpen(); }
    bool IsWindowReady(void) const override { return m_Widget.IsReady(); }
    void ShowText(int32_t Talker, const std::string& Text) override;
    std::vector<std::string> BreakText(const std::string& Text) const override;
    void RunCalls(const std::string& Calls) override;
    SoundHandle PlayVoice(const std::string& Line) override;
    void StopVoice(SoundHandle Voice) override;
    bool IsVoicePlaying(SoundHandle Voice) const override;
    float GetVoiceDuration(SoundHandle Voice) const override;

    const tp::res::ResourcePack* m_pTextPack = nullptr;
    const CTextDataMan* m_pTalkers = nullptr;
    TextLanguage m_Language = TextLanguage::English;
    RadioTexts m_Texts;
    WindowRadioWidget m_Widget;
    RadioPlayer m_Player;
    bool m_bEndsInEvents = true;
};
