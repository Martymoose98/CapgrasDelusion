#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/ButtonSelectionController.h"
#include "game/MenuInput.h"
#include "game/TitleMenu.h"
#include "libtp/res/ResourcePack.h"

/** @brief What follows on a choice: <ALT=number,<CB=function>>. 0x14045FF10 (read). */
struct InfoWindowChoice
{
    static constexpr int32_t kEnds = -1;

    int32_t m_Next = kEnds; // another window
    std::string m_Calls;
};

/** @brief A text of the information windows, taken apart. */
struct InfoWindowText
{
    std::string m_Title;                // the first line of the larger windows; empty in most
    std::string m_Text;                 // as it is shown: without the choices
    std::vector<std::string> m_Choices; // "Yes" and "No"
    int32_t m_LineCount = 0;            // chooses the size of the window

    std::vector<InfoWindowChoice> m_Results; // of the choices, one each
    int32_t m_Next = InfoWindowChoice::kEnds; // the window behind one without choices: column 1 of the row
    std::string m_StartCalls;                // of the row, not of the text
    std::string m_EndCalls;
};

/**
 * @brief Takes a text and its tags apart: 0x140462BF0 with 0x1404620A0 (read), and the lines 0x140463580 counts, the line of the choices
 * among them. Of the tags, <ALT=n>, <@ALT=n> and <CANCEL=n> are built. What the last two ask for, a choice that is chosen at first and
 * one for the cancel button, retail reads too and then overwrites when the window opens (0x140460F10), so they do nothing here either.
 */
InfoWindowText ParseInfoWindowText(std::string_view Title, std::string_view Text);

/** @brief The texts of the information windows in one language, by number. Ours: retail keeps the rows with the window. */
class InfoWindowTexts
{
public:
    static constexpr const char* kPackName = "snow/text/info_all";

    /** @brief Reads InfoWindow.<language>.inw, whose rows have 14 columns. */
    bool Load(const tp::res::ResourcePack& Pack, TextLanguage Language);

    /** @brief The rows of such a file. */
    bool Read(std::string_view File);

    /**
     * @brief Nothing for a number that is not there.
     * @param Parameters for the tags that stand for something else, as ExpandTextTags takes them
     */
    std::optional<InfoWindowText> Find(uint32_t Number, std::span<const int32_t> Parameters = {}) const;

private:
    struct Row
    {
        int32_t m_Next = InfoWindowChoice::kEnds;
        std::string m_Title;
        std::string m_Text; // with its tags
        std::string m_StartCalls;
        std::string m_EndCalls;
    };

    std::map<uint32_t, Row> m_Rows;
};

/** @brief The information windows' sounds, by their numbers in the sound table (read at their callers). */
enum class InfoWindowSound : uint32_t
{
    Decide = 2,  // 0x14045FF10
    Cursor = 5,  // 0x14045FF10; 0x14045FD60 when the choices come
    Open = 11,   // 0x14045E650
    Close = 12,  // 0x14045E8D0
};

/** @brief What an information window needs from the outside. Ours: retail's calls its widgets directly. */
class InfoWindowView
{
public:
    virtual ~InfoWindowView(void) = default;

    /** @brief Shows a window of the right size, with the choices but without the text. */
    virtual void OpenWindow(const InfoWindowText& Text) = 0;
    virtual void ShowText(const InfoWindowText& Text) = 0;

    /** @brief The mark beside a choice. */
    virtual void SetMarked(int32_t Choice, bool IsMarked) = 0;
    virtual void HideChoices(void) = 0;

    /** @brief The sign that the window waits for a button. */
    virtual void ShowWaitIcon(void) = 0;
    virtual void CloseWindow(void) = 0;
    virtual void HideWindow(void) = 0;

    /** @brief The choice under a point (0 to 1 over the picture), or -1. */
    virtual int32_t FindChoiceAt(float X, float Y) const = 0;
    virtual void PlaySe(InfoWindowSound Sound) = 0;
};

/**
 * @brief The window that asks the player something, without its pictures: retail's object at 0x144B24AA0, which has no class name; its
 * files are called InfoWindow. Built for one text, with choices or without; docs/title_screen.md describes it.
 */
class InfoWindow
{
public:
    static constexpr int32_t kNoChoice = -1;

    explicit InfoWindow(InfoWindowView& View) noexcept : m_View(View) {}

    /** @brief 0x14045F640 (read). The window comes with the next Update. */
    void Open(const InfoWindowText& Text);

    /** @brief One frame. 0x14045F590 with 0x140460640 (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /**
     * @brief The number of the choice, from the moment it is made until the next Open; kNoChoice before, and always for a text without
     * choices. 0x14045F630 (read).
     */
    int32_t GetChoice(void) const noexcept { return m_Choice; }
    bool IsOpen(void) const noexcept { return m_State != State::Closed; }

    /** @brief Whether a button would count now. */
    bool IsWaiting(void) const noexcept { return m_State == State::Choices || m_State == State::Waiting; }
    /** @brief Takes it away without an answer. */
    void Reset(void);

private:
    /** @brief One for retail's two: of the window (table 0x1412E2120) and of its text (table 0x1412E2158). */
    enum class State : uint32_t
    {
        Closed,
        Starting,
        Opening,
        Text,
        Choices,
        Waiting,
        Closing,
    };

    void UpdateText(float DeltaSeconds);
    void UpdateChoices(const MenuInput& Input, float DeltaSeconds);
    void Close(void);

    InfoWindowView& m_View;
    InfoWindowText m_Text;
    ButtonSelectionController m_Selection;
    State m_State = State::Closed;
    float m_TextSeconds = 0.0f;         // +0x920C of the text
    int32_t m_MarkedChoice = kNoChoice; // +0x48 of CTextSelector
    int32_t m_Choice = kNoChoice;       // +0x5C4E4
};
