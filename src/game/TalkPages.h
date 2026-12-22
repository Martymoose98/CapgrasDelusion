#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

/** @brief What a talk waits for behind a piece of its text. */
enum class TalkStop : uint8_t
{
    Page,   // the end of the page
    Button, // <STOP>: a button, then the text goes on below it
    Time,   // <WAIT=seconds>
    Choice, // the player chooses
};

/** @brief A piece of a page, which appears all at once. */
struct TalkPiece
{
    std::string m_Text; // of the page, from its beginning to the end of this piece
    TalkStop m_Stop = TalkStop::Page;
    float m_Seconds = 0.0f;
};

/**
 * @brief <LIST=number>text</LIST>: what the player can say, and the talk that follows. With <SCRIPT=place>text</SCRIPT> it is the place of the
 * choice in a list that a script has made.
 */
struct TalkChoice
{
    static constexpr int32_t kEnds = -1;
    static constexpr int32_t kNoPlace = -1;

    int32_t m_Talk = kEnds;
    std::string m_Text;
    int32_t m_Place = kNoPlace;
};

struct TalkPage
{
    std::vector<TalkPiece> m_Pieces;
    std::vector<TalkChoice> m_Choices; // of the last page only
};

/** @brief The lines of a text without tags; the codes 1 to 9 in it take no room. */
using TextBreaker = std::function<std::vector<std::string>(const std::string&)>;

/**
 * @brief The text of a sentence as the window shows it: a new page at <PAGE> and when the lines do not fit. 0x1404E1DD0 with the tags at
 * 0x1412F3938 (read). Never empty. Not here: the tags that no talk has (SE, ICON, ALT, WARP, BG).
 */
std::vector<TalkPage> MakeTalkPages(std::string_view Text, size_t LineCount, const TextBreaker& Break);
