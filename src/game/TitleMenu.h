#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/ChapterMenu.h"
#include "game/MenuInput.h"
#include "game/TextLanguage.h"

/** @brief The compositions the title drives. */
enum class TitleNode : uint32_t
{
    Title,
    MenuList,
    Button1,
    Button2,
    Button3,
    Button4,
    Warning,
    Warning2,
    SquareEnix,
    Toylogic,
    LogoBackground,
    Fade,
    Button5, // ours: the fourth button once more, a row further down
};

/** @brief The markers the title plays. */
enum class TitleMarker : uint32_t
{
    Open,
    Show,
    Close,
    Hide,
    Normal,
    Select,
    Enter,
    In,
    Out,
    Black,
    BlackOpen,
    BlackClose,
};

/** @brief The marker's name in the .tanda files. */
const char* GetTitleMarkerName(TitleMarker Marker) noexcept;

/**
 * @brief Which file and which layer a node is, for instance "ui/tanda/menu/title/title_menu" and "title/menu_list/menu_btn_01". The
 * first part of the layer is the composition.
 */
struct TitleNodePath
{
    const char* m_Pack;
    const char* m_Layer;
};

TitleNodePath GetTitleNodePath(TitleNode Node) noexcept;

/** @brief What a menu button can say. The numbers but the last are retail's (0x1404F28E0, read). */
enum class TitleText : uint32_t
{
    PressAnyButton = 0,
    NewGame = 1,
    LoadGame = 2,
    Easy = 3,
    Normal = 4,
    Hard = 5,
    Settings = 6,
    Profile = 7, // consoles
    Quit = 8,
    None = 9,
    Chapters = 10, // ours: there is no picture of it
};

/** @brief The yes/no windows of the title. The numbers are retail's (0x1404F1020, 0x1404F0DE0, read). */
enum class TitleDialog : uint32_t
{
    AutoBattle = 2270,
    Quit = 2751,
};

/** @brief The messages of the title, by their numbers among the information windows' texts (0x140BA0860, read). */
enum class TitleMessage : uint32_t
{
    NewGameLocked = 2290, // system message 47
};

enum class DialogAnswer : uint32_t
{
    Yes = 0,
    No = 1,
    Pending = 2,
};

/** @brief The title's sounds, by their numbers in the sound table (read at their callers). */
enum class TitleSound : uint32_t
{
    Decide = 2,
    Cursor = 5,
    Cancel = 7,
    GameStart = 120022,
};

/**
 * @brief What the title needs from the outside: compositions to play, and the windows, sounds and movies around them. Ours: retail's
 * widgets call tp::tanda and the other systems directly. The functions with a body stand for systems that are not built yet; they
 * log that and give the answer the player would mostly give.
 */
class TitleMenuView
{
public:
    virtual ~TitleMenuView(void) = default;

    /**
     * @brief Goes to a marker. When the node is at that marker already, its time is only reset with IsForced: the menu asks for the
     * same marker in every frame. 0x1407F1D50 (read).
     */
    virtual void PlayMarker(TitleNode Node, TitleMarker Marker, bool IsForced) = 0;

    /** @brief Whether Marker is the last one the node has reached; a node that has never played is at none. */
    virtual bool IsAtMarker(TitleNode Node, TitleMarker Marker) const = 0;

    /** @brief Layer is a path below Node, such as "off_txtimg/off_newgame_02en". */
    virtual void SetLayerVisible(TitleNode Node, const char* Layer, bool IsVisible) = 0;

    /** @brief The button under a point (0 to 1 over the picture), or -1. Retail asks its hit layers, 0x140089DF0. */
    virtual int32_t FindButtonAt(float X, float Y) const;

    virtual void PlaySe(TitleSound Sound);

    /** @brief The title's music, by its number in the sound table. It goes on when it is playing already. */
    virtual void PlayBgm(uint32_t Number);
    virtual void StopBgm(float Seconds);
    virtual void OpenDialog(TitleDialog Dialog);
    virtual DialogAnswer GetDialogAnswer(TitleDialog Dialog);

    /** @brief A window that only tells something; the menu waits until it is gone. */
    virtual void OpenMessage(TitleMessage Message);
    virtual bool IsMessageOpen(void) const { return false; }

    virtual void StartMovie(const char* Name);
    virtual void SkipMovie(void) {}
    virtual bool IsMoviePlaying(void) const { return false; }
};

/** @brief What the title has to know about the save files. Ours; retail reads flags in its system save (0x1411FDFEC). */
struct TitleSaveInfo
{
    bool m_bHasSave = false;         // any of its six save files (0x1404EF2B0)
    bool m_bIsNewGameLocked = false; // there are save files of the way to ending E, which has to be finished first (0x1404F1020)
    bool m_bShowsScene = false;      // flag 8 or 32: the 3D scene is seen behind the menu (0x1404EF6C0)
    bool m_bHasMusic = false;        // the setting for the music that follows an ending (0x1404EF4B2)
    uint32_t m_Endings = 0;          // EndingFlag; they choose the music (0x1404EF4A7)
    uint32_t m_LastSaveLanguage = 0; // TextLanguage; 0 when the game was never saved
};

/**
 * @brief The title screen without its pictures: the logos, "press any button", the main menu and the difficulty. Class name from RTTI
 * (vtable 0x140C06BE0); docs/title_screen.md describes it. The numbers of the states are retail's, their names ours.
 */
class TitleMenuRootSequence
{
public:
    enum class State : uint32_t
    {
        Logos = 0,
        Movie = 1,
        PressAnyButton = 2,
        LoadSettings = 3,
        CheckDlc = 4,
        MainMenu = 5,
        Difficulty = 6,
        Rename = 7,
        Chapters = 8, // ours
    };

    /** @brief Where to begin: TitleMenuContext +0x20 (read at 0x1404EEB60). */
    enum class StartMode : uint32_t
    {
        Logos = 0,
        PressAnyButton = 1,
        MainMenu = 2,
    };

    /** @brief What the player chose: TitleMenuContext +0x24 (read at 0x14070AE10). */
    enum class Result : uint32_t
    {
        NewGame = 0,
        LoadGame = 1,
        Settings = 2,
        None = 3,
        Chapter = 4, // ours: one of GetChapters
    };

    enum class Difficulty : uint32_t
    {
        Easy = 0,
        Normal = 1,
        Hard = 2,
    };

    static constexpr int32_t kButtonCount = 5; // DELIBERATE DIFFERENCE: retail has four, and nothing about chapters
    static constexpr int32_t kNoMusic = -1;

    TitleMenuRootSequence(TitleMenuView& View, TextLanguage Language, const TitleSaveInfo& Saves);

    /** @brief Call once, when the files of the title are loaded. Slot 7, 0x1404EEB60 (read). */
    void Start(StartMode Mode);

    /** @brief One frame. Slot 4, 0x1404EF2B0, with the test its owner makes before it, 0x1400837C0 (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief The player has chosen and the title is gone from the screen. */
    bool IsDone(void) const noexcept { return m_bIsDone; }

    /** @brief The player answered "quit" with yes. */
    bool IsQuitRequested(void) const noexcept { return m_bIsQuitRequested; }

    Result GetResult(void) const noexcept { return m_bIsDone ? m_Result : Result::None; }
    Difficulty GetDifficulty(void) const noexcept { return m_Difficulty; }
    State GetState(void) const noexcept { return m_State; }
    int32_t GetSelection(void) const noexcept { return m_Selection; }
    TitleText GetButtonText(int32_t Button) const { return m_Texts.at(static_cast<size_t>(Button)); }
    bool IsButtonEnabled(int32_t Button) const { return m_IsEnabled.at(static_cast<size_t>(Button)); }

    /** @brief The choice of a chapter. Ours. */
    const ChapterMenu& GetChapters(void) const noexcept { return m_Chapters; }

    /** @brief Whether input would count now. Ours, for tests. */
    bool IsListening(void) const;

    /** @brief While this is true, no input counts and no time passes. Slot 6, 0x140084030, and slot 7 of the widgets (read). */
    bool IsInTransition(void) const;

private:
    using TextSet = std::array<TitleText, kButtonCount>;

    void UpdateLogos(const MenuInput& Input, float DeltaSeconds);
    void UpdateMovie(const MenuInput& Input);
    void UpdatePressAnyButton(const MenuInput& Input, float DeltaSeconds);
    void UpdateLoadSettings(void);
    void UpdateMainMenu(const MenuInput& Input, float DeltaSeconds);
    void UpdateDifficulty(const MenuInput& Input, float DeltaSeconds);
    void UpdateChapters(const MenuInput& Input, float DeltaSeconds);
    void UpdateDialog(void);

    void EndLogos(void);
    void EnterMenu(State NewState);
    void FinishEnterMenu(void);
    void LeaveWith(Result Choice, bool IsClosing);
    void UpdateMusic(void);
    void StopMusic(void);

    bool HasWaited(float Seconds, float DeltaSeconds);
    bool UpdateSelection(const MenuInput& Input, float DeltaSeconds);
    bool StepSelection(uint8_t Button, int32_t Direction, float DeltaSeconds);
    bool IsDecided(const MenuInput& Input) const;
    void ApplySelection(void);

    void OpenNode(TitleNode Node);
    void CloseNode(TitleNode Node);
    void ShowLogo(TitleNode Logo);
    void PlayEnter(int32_t Button);
    void SetFade(void);
    void SetButtons(const TextSet& Texts, int32_t Selection);
    void SetButtonText(int32_t Button, TitleText Text);
    void SetLanguageLayers(void);
    void OpenDialog(TitleDialog Dialog);

    TitleMenuView& m_View;
    TextLanguage m_Language;
    TitleSaveInfo m_Saves;
    ChapterMenu m_Chapters;

    State m_State = State::Logos;                       // +0x40
    Result m_Result = Result::None;                     // +0x44
    Difficulty m_Difficulty = Difficulty::Normal;       // 0x1411FDFA8
    int32_t m_Selection = 1;                            // +0x68
    float m_RepeatTime = 0.0f;                          // +0x80
    float m_RepeatDelay = 0.0f;                         // +0x84
    int32_t m_Step = 0;                                 // +0x90 in the logos, +0x94 in the movie, +0xCC when loading
    float m_Timer = 0.0f;                               // +0x98 in the logos, +0xA0 at "press any button"
    TitleNode m_Logo = TitleNode::SquareEnix;           // LogoBaseWidget +0x90
    TitleDialog m_Dialog = TitleDialog::Quit;           // +0xA8
    TextSet m_Texts = { TitleText::None, TitleText::None, TitleText::None, TitleText::None, TitleText::None };
    std::array<bool, kButtonCount> m_IsEnabled = {};
    bool m_bIsReplicantMovie = true;                    // +0xA4
    bool m_bOpensTitle = false;                         // +0xA5
    bool m_bWaitsForDialog = false;                     // +0xA6
    bool m_bFillsMenu = false;                          // +0xC5
    bool m_bIsLeaving = false;                          // +0xC6
    bool m_bIsDone = false;                             // +0xC7
    bool m_bWasButtonPressed = false;                   // +0xD8
    bool m_bIsQuitRequested = false;
    int32_t m_Music = kNoMusic;                         // +0xE8
    bool m_bIsMusicPlaying = false;                     // +0xEC
};
