#pragma once

#include <map>
#include <memory>
#include <string>

#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/TextDataMan.h"
#include "game/TitleMenu.h"
#include "game/TitleScene.h"
#include "game/TitleSceneView.h"
#include "game/WindowInfoWidget.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The title on the screen: loads its files, gives the menu its input, moves the compositions and draws them. Ours: it stands
 * for retail's menu manager, UIUpdateTask, UIDrawTask and PassTanda, as far as the title needs them.
 */
class TitleScreen final : public MenuScreen, public TitleMenuView
{
public:
    /** @brief The size every composition of the UI is made for. */
    static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

    /** @param Saves what the system save says: after ending D or E the 3D scene is seen behind the menu. */
    TitleScreen(const InputManager& Input, TitleMenuRootSequence::StartMode Mode, TextLanguage Language, const TitleSaveInfo& Saves);

    /** @brief For the next time it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Language = Language; }

    /** @brief Where it begins the next time it is shown. */
    void SetStartMode(TitleMenuRootSequence::StartMode Mode) noexcept { m_StartMode = Mode; }

    /** @brief Whether there are save files now, for the next time it is shown; what an ending changes stays as it was. */
    void UpdateSaves(const TitleSaveInfo& Saves) noexcept
    {
        m_Saves.m_bHasSave = Saves.m_bHasSave;
        m_Saves.m_bIsNewGameLocked = Saves.m_bIsNewGameLocked;
        m_Saves.m_LastSaveLanguage = Saves.m_LastSaveLanguage;
    }

    bool HasFailed(void) const noexcept { return m_bFailed; }

    bool IsReady(void) const noexcept override { return m_Menu != nullptr || m_bFailed; }
    bool IsDone(void) const noexcept override { return m_Menu != nullptr && m_Menu->IsDone(); }
    bool IsClosed(void) const noexcept override { return m_Packs.empty(); }

    /** @brief Null until the files are there. */
    const TitleMenuRootSequence* GetMenu(void) const noexcept { return m_Menu.get(); }

    /** @brief How many frames have been recorded with the title in them. */
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

    void PlayMarker(TitleNode Node, TitleMarker Marker, bool IsForced) override;
    bool IsAtMarker(TitleNode Node, TitleMarker Marker) const override;
    void SetLayerVisible(TitleNode Node, const char* Layer, bool IsVisible) override;
    int32_t FindButtonAt(float X, float Y) const override;
    void PlaySe(TitleSound Sound) override;
    void PlayBgm(uint32_t Number) override;
    void StopBgm(float Seconds) override;
    void OpenDialog(TitleDialog Dialog) override;
    DialogAnswer GetDialogAnswer(TitleDialog Dialog) override;
    void OpenMessage(TitleMessage Message) override;
    void StartMovie(const char* pName) override;
    void SkipMovie(void) override;
    bool IsMoviePlaying(void) const override { return m_bHasMovie; }
    bool IsMessageOpen(void) const override { return m_bShowsMessage && m_Window.IsOpen(); }

private:
    static constexpr size_t kFramesInFlight = 2; // one is recorded while the other is replayed

    bool FailWith(const std::string& Reason);
    bool CreateNodes(void);
    bool HasScene(void) const noexcept { return m_Saves.m_bShowsScene; }
    void OpenWindow(uint32_t TextNumber);

    /** @brief The copyright line; the texts are looked up in the PACKs that OnInitialize has loaded. */
    void SetTexts(void);

    /** @brief The fourth button once more, a row further down, with nothing else of the title. */
    bool CreateFifthButton(void);

    /** @brief The word on the button for which the files have no picture. */
    void AddChapterButton(void);

    /** @brief The choice of a chapter, over everything else. */
    void AddChapters(void);
    void AddTasks(void);
    std::string GetPlaceName(int32_t Text) const;
    std::string GetChapterName(int32_t Number) const;

    enum class Look : uint8_t
    {
        Usual,
        Chosen,
        Unusable,
    };

    /** @brief A line of our own. @param Left its left end, or its middle with IsCentred */
    void AddLine(const std::string& Text, float Left, float Baseline, uint8_t Size, Look How, bool IsCentred = false);
    void AddRow(const std::string& Text, const std::string& State, const ChapterMenu::Box& Place, Look How);

    /** @brief What the yes/no windows are made of. */
    void SetWindowFiles(void);

    void UpdateMovie(float DeltaSeconds);

    /** @brief The composition node a TitleNode stands for; null when the file has none. */
    tp::tanda::CompositionNode* FindNode(TitleNode Node) const;

    const InputManager& m_Input;
    TitleMenuRootSequence::StartMode m_StartMode;
    TextLanguage m_Language;
    TitleSaveInfo m_Saves;
    std::map<std::string, tp::fnd::SharedHandle<tp::res::ResourcePack>> m_Packs;
    std::map<std::string, std::unique_ptr<tp::tanda::CompositionNode>> m_Roots; // by PACK
    std::unique_ptr<tp::tanda::CompositionNode> m_FifthButton; // a whole title, of which only that is seen
    std::map<TitleNode, tp::tanda::CompositionNode*> m_Nodes;
    CTextDataMan m_Texts;
    const tp::tanda::ResFontSdf* m_pFont = nullptr;
    std::unique_ptr<TitleMenuRootSequence> m_Menu;
    InfoWindowTexts m_WindowTexts;
    WindowInfoWidget m_WindowWidget;
    InfoWindow m_Window;
    bool m_bShowsMessage = false; // in the window, not a question
    bool m_bHasMovie = false;     // it plays, or is about to
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    TitleScene m_Scene;
    TitleSceneView m_SceneView;
    float m_SceneSeconds = 0.0f;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    bool m_bFailed = false;
};
