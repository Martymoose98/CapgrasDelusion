#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "LevelViewTask.h"
#include "game/TitleMenu.h"
#include "libtp/hid/Keyboard.h"

/** @brief A key that is pressed for a moment at a frame of the title, for tests. */
struct KeyPress
{
    uint64_t m_Frame;
    tp::hid::KeyCode m_Key;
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

    bool m_bShowsTextures = false;
    std::string m_PackName;
    std::string m_TextureName;

    std::vector<std::string> m_MapNames; // empty: the title
    std::string m_ViewedMap;             // empty: none is shown
    std::optional<ViewPoint> m_ViewPoint;
    uint32_t m_ShownPicture = 0;
    float m_Ev = 0.0f;
    ModelChoice m_Model;
    uint32_t m_Stage = 0; // whose surroundings a map gets; 0: none

    std::string m_CapturePath;
    uint64_t m_CaptureFrame = kFirstShownFrame;
    uint64_t m_FrameCount = 0;    // 0: until the window is closed
    std::vector<KeyPress> m_Keys; // empty: the player's own devices
    bool m_bDebugLayer = false;
    bool m_bTakeFocus = true;
    bool m_bIsHidden = false; // the window is never shown, but everything is drawn
    bool m_bHasSound = true;

    /** @brief What to write when the command line is not understood. */
    static const char* GetUsage(void) noexcept;

    /** @brief False when there is an option or a value that is not known. */
    bool Parse(int32_t Count, char** Arguments);

private:
    bool ParseFlag(const std::string& Name);
    bool ParseValue(const std::string& Name, const char* Value);
};
