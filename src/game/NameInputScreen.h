#pragma once

#include <array>
#include <memory>
#include <string>

#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/NameInput.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "game/WindowInfoWidget.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The question for the player's name on the screen, as TitleScreen is for the title. Ours. Its yes/no windows are the usual
 * information windows, which look alike; retail's are part of this picture (window_yesno).
 */
class NameInputScreen final : public MenuScreen, public NameInputView
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_input_name"; // in the widget's parameters

    explicit NameInputScreen(const InputManager& Input);

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }
    void SetForbiddenName(std::string Name) { m_ForbiddenName = std::move(Name); }

    /** @brief What it asks, 0 for the question of a new game, and whether a script judges the answer; before it is shown. */
    void SetQuestion(int32_t HeadingText, bool IsJudged) noexcept
    {
        m_HeadingText = HeadingText;
        m_bIsJudged = IsJudged;
    }

    /** @brief Written by itself when the field is there, and then confirmed by nobody. For tests. */
    void SetTypedText(std::u16string Text) { m_TypedText = std::move(Text); }

    /** @brief Null until the files are there, and when it is over. */
    const NameInputRootSequence* GetSequence(void) const noexcept { return m_Sequence.get(); }
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Sequence != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_Sequence != nullptr && m_Sequence->IsDone()); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept;
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Window,
        Pack_Select,
        Pack_Mark,
        Pack_Count,
    };

    bool CreatePicture(void);

    void ShowName(const std::string& Name, int32_t Letters, int32_t MostLetters) override;
    std::string GetText(NameText Number) const override { return m_Texts.Get(static_cast<int32_t>(Number)); }
    bool HasLetters(const std::string& Name) const override;
    void OpenWindow(const std::string& Text, bool HasChoices) override;
    void ShowField(void) override;
    Answer GetAnswer(void) const override;
    void Close(void) override;
    bool IsGone(void) const override;

    const InputManager& m_Input;
    std::string m_ForbiddenName;
    int32_t m_HeadingText = 0;
    bool m_bIsJudged = false;
    std::u16string m_TypedText;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Texts;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pWindow = nullptr; // with the heading and the field
    tp::tanda::CompositionNode* m_pField = nullptr;
    WindowInfoWidget m_QuestionWidget;
    InfoWindow m_Question;
    bool m_bHasChoices = false;
    std::unique_ptr<NameInputRootSequence> m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    bool m_bHasFailed = false;
};
