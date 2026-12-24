#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"

/**
 * @brief The windows over a map: brings their files, lets them run and draws them into the picture. Ours: in retail each has its own files
 * and its place in the UI's task, and the object at 0x14277E230 updates the radio and the captions (0x1400CCAA0, read).
 */
class GameWindows
{
public:
    static GameWindows& GetInstance(void);

    /** @brief Asks for the files. They stay until Finalize, whatever maps come and go. */
    void Load(TextLanguage Language);

    /** @brief A script must not run before: what it says would be lost. */
    bool IsLoading(void) const noexcept;

    /**
     * @brief One frame, before the scripts have theirs.
     * @param pPhase the name of the map's script, whose first letter chooses the texts; empty for none
     */
    void Update(float DeltaSeconds, const char* pPhase);

    /** @brief At the end of a map: nothing of it is said any more. A part of 0x1400CC1B0 (read). */
    void CloseAll(void);

    /**
     * @brief On which side of the fade something lies. Retail draws all documents of the user interface by a number, the lowest first
     * (0x14008CB26 and 0x1400848E0, read), which begins with the layer in the widget's file: 0 is what is there while one plays, 1 menus
     * and the cards of the scenes, 2 the fade, 3 captions, talks and information windows (measured in all 414 files).
     */
    enum class Side : size_t
    {
        BelowFade,
        AboveFade,
        Count,
    };

    /** @brief Whether captions are drawn at all; they go on unseen. Ours, for a program that can turn them off while a scene runs. */
    void SetCaptionsShown(bool Value) noexcept { m_bShowsCaptions = Value; }

    /** @brief Draws the open ones of a side over the picture, outside any pass. */
    void Record(tp::rhi::CommandList& Commands, const tp::gx::PictureTarget& Picture, uint64_t Frame, Side Which);
    void Finalize(void);

private:
    /** @brief Which of the PACKs is which. */
    enum Pack : size_t
    {
        Pack_Shaders,
        Pack_Font,
        Pack_TalkTexts, // with the speakers' names
        Pack_RadioTexts,
        Pack_RadioPicture,
        Pack_TalkPicture,
        Pack_Select, // the buttons of choices
        Pack_Line,   // below the marked one
        Pack_Arrow,
        Pack_InfoTexts,
        Pack_InfoPicture,
        Pack_Mark,        // beside the marked answer of an information window
        Pack_CommonTexts, // of things, places and quests
        Pack_Items,
        Pack_Quests,
        Pack_SnowQuests,
        Pack_Words, // for magic and weapons
        Pack_Tutorials,
        Pack_Documents,
        Pack_Fish,
        Pack_CaptionTexts,
        Pack_CaptionPicture,
        Pack_CaptionBoard,
        Pack_Battle, // the gauges and the small map's frame
        Pack_MapIcons,
        Pack_Signs,  // of buttons and keys, inside texts
        Pack_Keys,
        Pack_LevelUp,
        Pack_ItemNotes,
        Pack_MenuIcon, // the place of a picture in front of a name
        Pack_Count,
    };

    GameWindows(void) = default;

    void TakeFiles(void);
    void ChooseTexts(const char* pPhase);

    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Talkers;
    std::array<tp::fwk::tanda::RenderProcessDefault, static_cast<size_t>(Side::Count)> m_Renderers;
    char m_StoryPart = '\0';
    bool m_bShowsCaptions = true;
    bool m_bIsReady = false;
    bool m_bHasFailed = false;
};
