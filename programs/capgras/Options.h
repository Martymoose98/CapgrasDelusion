#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "LevelViewTask.h"
#include "SceneViewTask.h"
#include "game/Chapters.h"
#include "game/TitleMenu.h"
#include "libtp/hid/Keyboard.h"

/** @brief A key that is pressed for a moment at a frame of the title, for tests. */
struct KeyPress // in the menus
{
    uint64_t m_Frame;
    tp::hid::KeyCode m_Key;
    uint32_t m_PadButtons;     // PadButtons, instead of a key
    uint32_t m_HeldFrames = 0; // how long it is held, 0 for a short moment

    /** @brief Or what the mouse does in each of its frames, which then lies over the window: pixels, turns of the wheel, MouseButtons. */
    struct MouseMove
    {
        int32_t m_X = 0;
        int32_t m_Y = 0;
        int32_t m_Wheel = 0;
        uint8_t m_Buttons = 0;
        float m_PointX = -1.0f; // where it goes to and stays, 0 to 1 over the picture; below 0 where it is
        float m_PointY = -1.0f;

        bool IsNone(void) const noexcept { return m_X == 0 && m_Y == 0 && m_Wheel == 0 && m_Buttons == 0 && m_PointX < 0.0f; }
    };

    MouseMove m_Mouse;

    bool IsKey(void) const noexcept { return m_PadButtons == 0 && m_Mouse.IsNone(); }
};

/** @brief The command line. Ours: retail takes none. */
struct Options
{
    static constexpr uint64_t kFirstShownFrame = 3; // a frame is shown one frame after it was recorded

    std::string m_GameFolder; // empty, or ending in a slash; empty is retail's way, the working folder
    TitleMenuRootSequence::StartMode m_StartMode = TitleMenuRootSequence::StartMode::Logos;
    std::optional<TextLanguage> m_Language; // none: the save's, or without one that of the Windows user
    uint32_t m_Endings = 0;                 // EndingFlag; none: those of the save
    std::string m_SavePath;                 // empty: the player's own file, which is only read
    bool m_bUsesSave = true;
    std::string m_SaveFolder; // where ours go; empty: the usual folder, or none without the player's saves

    bool m_bShowsTextures = false;
    std::string m_PackName;
    std::string m_TextureName;

    std::vector<std::string> m_MapNames; // empty: the title
    std::string m_ViewedMap;             // empty: none is shown
    std::optional<ViewPoint> m_ViewPoint;
    std::optional<uint32_t> m_ShownPicture; // none: the finished one, or with nothing but a model the one with a lamp of ours
    std::optional<float> m_Ev;      // none: what the stage and the picture give
    std::optional<StageId> m_Stage; // whose surroundings a map gets; none: its own
    tp::gx::LodOption m_Detail;     // how near a mesh has to be for its finest level of detail
    bool m_bChoosesDetail = false;  // else the player's settings say it
    ModelChoice m_Model;
    std::optional<int32_t> m_Radio; // a number of the radio that is heard over the viewed map
    std::optional<int32_t> m_Talk;  // the same for a talk
    int32_t m_TalkKind = 0;         // TalkWindowKind; 0 for the usual one
    std::optional<int32_t> m_Caption;
    std::vector<int32_t> m_Flags;   // of the story, for a script
    std::vector<int32_t> m_Chapter; // where the game begins, from 1 on, and then the chapters whose tasks are done before it
    std::vector<std::pair<int32_t, int32_t>> m_Things; // that the player has: the number and how many
    int32_t m_Money = 0;                               // more than there is
    int32_t m_Level = 0;                               // of the player; 0: what the save says
    std::vector<int32_t> m_Info;    // an information window, and the numbers for the tags in its text
    std::optional<float> m_ResolutionScale; // none: what the save says, and how fast the GPU is

    bool m_bShowsSceneList = false; // the viewer of the scenes, in place of the game
    std::string m_FirstScene;       // which is played at once; empty: none
    int32_t m_FirstSceneCut = 0;
    std::optional<SceneViewTask::TestRun> m_SceneTest;

    std::string m_CapturePath;
    std::vector<uint64_t> m_CaptureFrames = { kFirstShownFrame }; // the second picture and those after it have their number in the name
    std::vector<float> m_CaptureSceneTimes; // seconds of a scene, rising: a picture at each, instead of the one above
    uint64_t m_FrameCount = 0;    // 0: until the window is closed
    std::vector<float> m_FrameTimes; // seconds that the frames count, over and over; empty: by the clock
    std::string m_GpuTimesPath;   // empty: nothing is measured
    std::string m_BindingsPath;   // empty: nobody looks at what the shaders miss
    std::vector<KeyPress> m_Keys; // empty: the player's own devices
    int32_t m_GiveUps = 0;        // so many times the player leaves by "Exit" after losing, whatever m_Keys says; then those count again
    std::string m_TypedText; // into the question for a name
    bool m_bDebugLayer = false;
    bool m_bTakeFocus = true;
    bool m_bIsHidden = false; // the window is never shown, but everything is drawn
    bool m_bHasSound = true;
    bool m_bHasScenes = true;
    bool m_bPausesWithoutFocus = true;
    std::string m_SoundFile; // in place of the speakers; empty for the speakers

    /** @brief What to write when the command line is not understood. */
    static const char* GetUsage(void) noexcept;

    /** @brief False when there is an option or a value that is not known. */
    bool Parse(int32_t Count, char** Arguments);

    /** @brief The chapter where the game begins and the tasks that are done before it; none without --chapter, or if that cannot be. */
    std::optional<std::pair<const Chapter*, StoryTasks>> FindChapter(void) const noexcept;

    /** @brief A model without a map has no light of its own to be seen by. */
    uint32_t GetShownPicture(void) const noexcept
    {
        static constexpr uint32_t kLampOfOurs = 0;

        const bool HasOnlyModel = m_ViewedMap.empty() && !m_Model.m_PackName.empty();

        return m_ShownPicture.value_or(HasOnlyModel ? kLampOfOurs : LevelViewTask::kFinishedPicture);
    }

private:
    bool ParseFlag(const std::string& Name);

    /** @brief What can stand behind --scenes. */
    void ParseSceneList(const std::string& Value);
    bool ParseValue(const std::string& Name, const char* Value);
};
