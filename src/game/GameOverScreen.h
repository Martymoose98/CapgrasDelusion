#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "game/GameOverMenu.h"
#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/UiFont.h"
#include "game/WindowInfoWidget.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/** @brief The menu after the player's death on the screen, over the black that the script leaves. Ours; retail's is GameOverWidget. */
class GameOverScreen final : public MenuScreen, public GameOverView
{
public:
    static constexpr const char* kPackName = "ui/tanda/menu/game_over/game_over"; // in the widget's parameters

    explicit GameOverScreen(const InputManager& Input);

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    /** @brief What the player has chosen. If there is no picture the game goes on again. */
    GameOverRootSequence::Result GetResult(void) const noexcept;

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept;

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Sequence != nullptr; }
    bool IsDone(void) const noexcept override { return GetResult() != GameOverRootSequence::Result::None; }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;
    static constexpr size_t kButtonCount = GameOverRootSequence::kButtonCount;

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Shaders,
        Pack_Font,
        Pack_WindowTexts,
        Pack_Window,
        Pack_Select,
        Pack_Mark,
        Pack_Count,
    };

    bool CreatePicture(void);
    void ShowWord(const tp::tanda::CompositionNode& Button, bool IsTitle) const;

    void SetChosen(int32_t Button, bool IsChosen) override;
    void PlayEnter(int32_t Button) override;
    int32_t FindButtonAt(float X, float Y) const override;
    void OpenQuestion(void) override;
    bool IsQuestionOpen(void) const override { return m_Question.IsOpen(); }
    bool HasSaidYes(void) const override { return m_Question.GetChoice() == 0; }
    void PlaySe(GameOverSound Sound) override;
    void Close(void) override;
    bool IsGone(void) const override;

    const InputManager& m_Input;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    InfoWindowTexts m_WindowTexts;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    std::array<tp::tanda::CompositionNode*, kButtonCount> m_Buttons = {};
    WindowInfoWidget m_QuestionWidget;
    InfoWindow m_Question;
    std::unique_ptr<GameOverRootSequence> m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bHasFailed = false;
};
