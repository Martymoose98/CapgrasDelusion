#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/SaveMenu.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "game/WindowInfoWidget.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The menu with the save files on the screen, over everything else, as TitleScreen is for the title. Ours: in retail its widgets
 * (SaveloadBaseWidget, WhiteBookWidgetBase, CommonBgMenuWidget) hang in the UI's task.
 */
class SaveMenuScreen final : public MenuScreen, public SaveMenuView
{
public:
    using Mode = SaveloadMenuRootSequence::Mode;

    static constexpr const char* kPackName = "ui/tanda/menu/saveload/saveload"; // in the widget's parameters
    static constexpr const char* kBackPackName = "ui/tanda/common/back";
    static constexpr const char* kBookPackName = "ui/tanda/menu/white_book/white_book";

    explicit SaveMenuScreen(const InputManager& Input);

    /** @brief Menu number 17, LostSaveDataSequence: a scene, in which the player only looks on. */
    void SetFadesOut(void) noexcept { m_bFadesOut = true; }

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    /** @brief What it is for, and the mail box where the player stands; before it is shown. */
    void SetPurpose(Mode Purpose, int32_t SavePoint, bool IsAfterEndingD = false) noexcept;

    /** @brief The file that was saved or loaded; SaveloadMenuRootSequence::kNoSlot for none. */
    int32_t GetSlot(void) const noexcept { return m_DoneSlot; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Sequence != nullptr || (m_bFadesOut && m_Root != nullptr); }
    bool IsDone(void) const noexcept override
    {
        return m_bHasFailed || (m_Sequence != nullptr && m_Sequence->IsDone()) || (m_bFadesOut && m_FadeStep == FadeStep::Gone);
    }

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
        Pack_Back,
        Pack_Book,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_WindowTexts,
        Pack_Window,
        Pack_Select,
        Pack_Mark,
        Pack_Count,
    };

    /** @brief What the rows do then. */
    enum class FadeStep : uint32_t
    {
        Wait,
        Fades, // a file
        Pause, // before the next one
        Rest,
        Closes,
        Gone,
    };

    void BeginFading(void);
    void UpdateFading(float DeltaSeconds);

    bool CreatePicture(void);
    void ShowHeadings(const tp::tanda::CompositionNode& Menu) const;

    const GameSaveData* GetFile(int32_t Slot) const override;
    bool IsFileValid(int32_t Slot) const override;
    bool Save(int32_t Slot) override;
    void Load(int32_t Slot) override;
    void ShowRow(int32_t Row, const GameSaveData* pFile) override;
    void SetRowLook(int32_t Row, bool IsChosen, bool IsUsable) override;
    int32_t FindRowAt(float X, float Y) const override;
    void OpenMessage(SystemMessage Message) override;
    bool IsMessageOpen(void) const override { return m_Message.IsOpen(); }
    bool HasSaidYes(void) const override { return m_Message.GetChoice() == 0; }
    void PlaySe(SaveMenuSound Sound) override;
    void Close(void) override;
    bool IsGone(void) const override;

    const InputManager& m_Input;
    Mode m_Mode = Mode::Load;
    int32_t m_SavePoint = 0;
    bool m_bIsAfterEndingD = false;
    int32_t m_DoneSlot = SaveloadMenuRootSequence::kNoSlot;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Texts;
    InfoWindowTexts m_WindowTexts;
    std::unique_ptr<tp::tanda::CompositionNode> m_Back;
    std::unique_ptr<tp::tanda::CompositionNode> m_Book;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    std::array<tp::tanda::CompositionNode*, SaveloadMenuRootSequence::kRowCount> m_Rows = {}; // save_data_01 to 03
    WindowInfoWidget m_MessageWidget;
    InfoWindow m_Message;
    bool m_bIsMessageAnswered = true; // by a button
    std::unique_ptr<SaveloadMenuRootSequence> m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    bool m_bHasFailed = false;
    bool m_bFadesOut = false;
    FadeStep m_FadeStep = FadeStep::Wait; // +0x48 of LostSaveDataSequence, which has a number for each file
    int32_t m_FadeRow = 0;
    float m_FadeSeconds = 0.0f;
    bool m_bHasMarked = false; // +0x5C: the second sound of a file is out
};
