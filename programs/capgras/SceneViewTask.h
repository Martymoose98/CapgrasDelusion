#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "LevelViewTask.h"
#include "SceneList.h"
#include "game/InputManager.h"
#include "game/MenuRepeat.h"
#include "game/TextLanguage.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/tanda/ResFontSdf.h"

/**
 * @brief The viewer of the scenes: a list of all that the archives have, from which one is chosen and played, with a camera that can fly.
 * DELIBERATE ADDITION: the game has nothing like it. It only uses what the game has, CEventMan among it, and draws over LevelViewTask,
 * which shows the maps.
 *
 * A scene's map comes by its own script, but only as far as that names the level and sets it up: the script is held before its `start`,
 * which would begin the story there.
 */
class SceneViewTask final : public tp::fwk::GameLoopTask
{
public:
    /** @brief For tests: all scenes, one after the other. */
    struct TestRun
    {
        float m_Seconds = 0.0f; // of each scene, and then its last cut, one in the middle and the first are gone to; 0: to its end
        std::string m_First;    // the scene to begin with; empty: the first of all
    };

    SceneViewTask(LevelViewTask& Level, const InputManager& Input) noexcept : m_Level(Level), m_Input(Input) {}

    void SetLanguage(TextLanguage Language) noexcept { m_Language = Language; }

    /** @brief A scene that is played as soon as the list is there, and the cut where it begins, from 0 on. */
    void SetFirstScene(std::string Name, int32_t Cut);
    void SetTestRun(TestRun Run) { m_TestRun = std::move(Run); }

    bool OnInitialize(State Next) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;
    bool OnFinalize(void) override;

    /** @brief Nobody wants to see any more. */
    bool IsDone(void) const noexcept { return m_bIsDone; }
    bool HasFailed(void) const noexcept { return m_bHasFailed; }
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    /** @brief In a test run, once a scene: its name, as soon as half of what is played of it is over. */
    std::string TakeNameForPicture(void) noexcept { return std::exchange(m_NameForPicture, {}); }

private:
    static constexpr size_t kFramesInFlight = 2;

    enum class Step
    {
        ListComes, // its files are read
        List,
        MapComes,
        SceneComes, // its files
        Plays,
    };

    /** @brief The two files that it draws with. */
    enum Pack : size_t
    {
        Pack_Shaders,
        Pack_Font,
        Pack_Count,
    };

    const SceneEntry& GetScene(void) const { return m_Scenes.GetScenes()[m_Scene]; }

    // The list.

    void UpdateList(float DeltaSeconds);

    /** @brief Letters, digits and "_" choose the scenes with that in their name. */
    void UpdateFilter(void);
    void ApplyFilter(void);
    void Select(ptrdiff_t Row) noexcept;

    // From the list to the scene, and back.

    void Choose(size_t Scene);

    /** @brief The map of the chosen scene, in the place of the one that is there or as the first. */
    void BringMap(void);
    bool IsMapThere(void) const;
    void LoadScene(void);

    /**
     * @brief Back to the list.
     * @param Result what the log and the list say about it
     * @param HasPlayed whether it has been seen, all or a part of it
     */
    void EndScene(const std::string& Result, bool HasPlayed);

    /** @brief Whether the step that it is in takes longer than it ever should. */
    bool IsTooLate(void) const noexcept;
    void SetStep(Step Next) noexcept;

    // While it plays.

    void UpdatePlaying(void);
    void SetPaused(bool IsPaused);

    /** @brief To a moment of the scene: to the beginning of its cut, and from there on without pictures. */
    void GoTo(double Seconds);
    void GoToNeighbour(int32_t Cuts);

    // The test run.

    void AdvanceTest(void);
    void BeginNextTest(void);
    void LogTest(void) const;

    // The picture.

    void AddLine(const std::string& Text, float Left, float Top, uint8_t Size, const std::array<float, 3>& Color,
                 tp::tanda::TextAlignX Align = tp::tanda::TextAlignX::Left);
    void AddList(void);
    void AddKeys(void);
    void AddWaiting(void);
    size_t GetFirstRow(void) const noexcept;

    LevelViewTask& m_Level;
    const InputManager& m_Input;
    TextLanguage m_Language = TextLanguage::English;

    SceneList m_Scenes;
    Step m_Step = Step::ListComes;
    std::chrono::steady_clock::time_point m_StepSince;
    std::string m_FirstName; // to be played when the list is there; empty: none
    int32_t m_FirstCut = 0;

    std::string m_Filter;
    std::vector<size_t> m_Shown; // the scenes that go with it
    size_t m_Selected = 0;       // of these
    MenuRepeat m_RowRepeat;
    MenuRepeat m_PageRepeat;
    std::string m_Message; // what became of the last scene

    size_t m_Scene = 0; // the one that is played, or was
    bool m_bHasMapBegun = false; // so there is one, or one comes
    bool m_bIsPaused = false;
    bool m_bNeedsSound = false; // it was gone back or on during the pause
    bool m_bShowsKeys = true;
    bool m_bShowsCaptions = true;

    std::optional<TestRun> m_TestRun;
    std::vector<size_t> m_TestOrder;
    size_t m_NextTest = 0;
    std::vector<std::string> m_NotPlayed; // what became of them
    std::string m_NameForPicture;
    bool m_bHasPicture = false;
    int32_t m_TestJumps = 0; // that have been in this scene

    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    const tp::tanda::ResFontSdf* m_pFont = nullptr;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    std::array<tp::rhi::RefPtr<tp::rhi::CommandList>, kFramesInFlight> m_Lists;
    uint64_t m_DrawnFrames = 0;
    bool m_bHasFailed = false;
    bool m_bIsDone = false;
};
