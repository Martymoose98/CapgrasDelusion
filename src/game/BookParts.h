#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/ButtonHelp.h"
#include "game/MenuParts.h"
#include "game/MenuRepeat.h"
#include "game/TextDataMan.h"
#include "game/UiColors.h"
#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @file
 * @brief What the tabs of the book share: lists, the small plates beside a row, a page of text, and the box at the lower edge. In retail
 * each is a widget with a class of its own (white_book_select_list, white_book_quest_explanation and so on); the names are ours.
 */

/** @brief The book's sounds, by the numbers of 0x1403CAA30. Read in the functions of the tabs, but for the one at the start. */
enum class BookSound : uint32_t
{
    Choose = 2,
    Step = 5,
    Count = 6,
    Back = 7,
    Refused = 8,
    TurnPage = 9,
    PageDown = 10, // and up again
    Open = 13,     // inferred: the large map has it with the same sound at its end
    Close = 14,
    SetWord = 18,
    Fragment = 30, // one more of them appears on the last page
    TakeWeapon = 42,
};

/** @brief A line of a list. */
struct BookRow
{
    int32_t m_Number = 0;
    std::string m_Name;
    std::string m_Right;                 // the level of a weapon
    std::optional<int32_t> m_Count = {}; // how many there are,
    std::optional<int32_t> m_Most = {};  // and how many there can be
    const char* m_pIcon = nullptr;       // a picture that all documents share, by its name
    bool m_bIsNew = false;               // the player has not looked at it yet
    bool m_bIsChecked = false;           // the weapon in the hand
    bool m_bIsGrey = false;              // only says that there is nothing
    bool m_bIsNothing = false;           // nothing can be chosen there
};

/** @brief What is different between the pages of the book and the lists on the dark, which menus outside of it have. */
struct BookLook
{
    const char* m_TextLayer; // of a row
    const char* m_LineLayer; // below it, while it is marked
    menu_parts::Part m_Line;
    const char* m_UpLayer; // the arrows
    const char* m_DownLayer;
    menu_parts::Part m_Up;
    menu_parts::Part m_Down;
    const char* m_RowMarker;
    const char* m_OtherBarBase; // of the bar beside a list, for the other look; null for none

    static const BookLook kPaper;
    static const BookLook kDark;
};

/** @brief The files and the few things that every part of the book needs. All that is in it has to stay as long as the book. */
class BookTools
{
public:
    static constexpr int32_t kNextText = 100; // most texts that belong together are so far apart

    const BookLook* m_pLook = &BookLook::kPaper;
    const UiFont* m_pFont = nullptr;
    const CTextDataMan* m_pTexts = nullptr;
    const tp::res::ResourcePack* m_pCheck = nullptr;
    const tp::res::ResourcePack* m_pArrow = nullptr;
    const tp::res::ResourcePack* m_pLine = nullptr;
    const tp::res::ResourcePack* m_pMark = nullptr;
    const tp::res::ResourcePack* m_pNew = nullptr;
    const tp::res::ResourcePack* m_pIcon = nullptr;
    const tp::res::ResourcePack* m_pTitleIcon = nullptr;
    const tp::res::ResourcePack* m_pWeapon = nullptr;
    const tp::res::ResourcePack* m_pMapIcons = nullptr;
    const tp::res::ResourcePack* m_pPlace = nullptr; // the picture of the place where the player is, for who has its map
    int32_t m_PlaceNumber = -1;                      // AreaMap's
    std::optional<ui_colors::TextColor> m_Grey;
    tp::tanda::CompositionNode* m_pBox = nullptr; // at the lower edge, for what is marked

    /** @brief A text of the menus with the player's name where it belongs. */
    std::string GetText(int32_t Number) const;

    void SetText(const tp::tanda::CompositionNode& Owner, const char* Layer, const std::string& Text) const;
    void SetText(const tp::tanda::CompositionNode& Owner, const char* Layer, int32_t Number) const
    {
        SetText(Owner, Layer, GetText(Number));
    }

    /** @brief The colour of what cannot be done, or the layer's own again. */
    void SetGrey(const tp::tanda::CompositionNode& Owner, const char* Layer, bool IsGrey) const;

    /** @brief A heading: a composition with a text in it. */
    void SetHeading(const tp::tanda::CompositionNode& Owner, const char* Layer, const std::string& Text) const;

    static void SetShown(const tp::tanda::CompositionNode& Owner, const char* Layer, bool IsShown);

    /** @brief The picture in front of a row or a heading, whose composition a list or a page has made with AttachIcon. */
    tp::tanda::CompositionNode* AttachIcon(const tp::tanda::CompositionNode& Owner) const;
    static void ShowIcon(tp::tanda::CompositionNode* pIcon, const char* Name);

    /** @brief The picture that says "all", in the player's language. In 0x14044C880 (read at its callers). */
    const char* GetAllIcon(void) const;

    /** @brief The book's own signs before a heading, one that moves for the page that is open. */
    void AttachTitleIcon(const tp::tanda::CompositionNode& Owner, const char* Layer) const;

    void PlaySe(BookSound Sound) const;

    /** @brief The box with a text. */
    void ShowBox(const std::string& Text) const;
    void ShowBox(int32_t Number) const { ShowBox(GetText(Number)); }

    /** @brief What a line of the box compares. */
    struct Compared
    {
        std::string m_Title;
        std::string m_Before;
        std::string m_After; // empty: only one value, without the arrow
    };

    /** @brief The box with up to three lines. */
    void ShowBox(std::span<const Compared> Lines) const;
    void HideBox(void) const;
};

/** @brief A list with a mark that goes up and down. */
class BookList
{
public:
    /**
     * @param Content the page with the list, its arrows and the bar beside it
     * @param Suffix of the names of the arrows and of the bar: a page that has two lists numbers them
     * @return false when something of it is missing
     */
    bool Create(const BookTools& Tools, const tp::tanda::CompositionNode& Content, const char* Layer, const char* Suffix);

    /** @brief Other rows; the mark goes to one of them, and the list to where it is seen. */
    void SetRows(std::vector<BookRow> Rows, int32_t Cursor = 0);

    /** @brief With it the arrows and the bar go and come. */
    void SetVisible(bool IsVisible);

    /** @brief The line below the marked row: not while the player is somewhere else. */
    void SetMarked(bool IsMarked);

    /** @brief Writes what is seen of it. To be called when something in the rows has changed. */
    void Show(void);

    /** @brief Whether the mark went to another row in this frame. With its sound. */
    bool Move(const MenuInput& Input, float DeltaSeconds);

    /** @brief The player decides for the marked row. */
    bool IsChosen(const MenuInput& Input) const;

    bool IsEmpty(void) const noexcept { return m_Rows.empty(); }
    std::vector<BookRow>& GetRows(void) noexcept { return m_Rows; }
    const std::vector<BookRow>& GetRows(void) const noexcept { return m_Rows; }
    int32_t GetCursor(void) const noexcept { return m_Cursor; }

    /** @brief The marked row, which must be there. */
    BookRow& GetRow(void) noexcept { return m_Rows[static_cast<size_t>(m_Cursor)]; }

    /** @brief How far down on the page the marked row is, from 0. */
    int32_t GetPlace(void) const noexcept { return m_Cursor - m_First; }

    /** @brief The row under the pointer, or -1. */
    int32_t FindRowAt(float X, float Y) const;

    /** @brief How far a list has to be scrolled so that a row is seen: as little as possible. */
    static int32_t FindFirst(int32_t First, int32_t Cursor, int32_t Seen, int32_t Count) noexcept;

private:
    static constexpr size_t kRowsInFile = 10;

    struct Row
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pLine = nullptr; // below the marked one
        tp::tanda::CompositionNode* m_pIcon = nullptr;
    };

    void ShowRow(const Row& Place, const BookRow& What, bool IsMarked) const;
    void ShowBar(void) const;

    const BookTools* m_pTools = nullptr;
    const tp::tanda::CompositionNode* m_pContent = nullptr;
    std::string m_Suffix;
    tp::tanda::CompositionNode* m_pNode = nullptr;
    std::array<Row, kRowsInFile> m_Places;
    int32_t m_Seen = 0; // how many rows are seen at a time
    std::vector<BookRow> m_Rows;
    int32_t m_Cursor = 0;
    int32_t m_First = 0;
    bool m_bIsVisible = true;
    bool m_bIsMarked = true;
    MenuRepeat m_Steps;
};

/** @brief What opens beside a row: a plate with one to three things that can be done; behind it a number and two answers. */
class BookDialog
{
public:
    static constexpr size_t kMostLines = 3;

    /** @param Content has one of them beside each row that is seen */
    bool Create(const BookTools& Tools, const tp::tanda::CompositionNode& Content);

    /** @param Place of the row on the page */
    void Open(int32_t Place, std::vector<std::string> Lines, size_t Marked);

    /** @brief How many of them, from one to Most. */
    void OpenCount(int32_t Most, std::vector<std::string> Answers);
    void Close(void);

    bool IsOpen(void) const noexcept { return m_Place >= 0; }
    bool HasCount(void) const noexcept { return IsOpen() && m_bHasCount; }

    /** @brief The mark, and the number. With their sounds. */
    void Move(const MenuInput& Input, float DeltaSeconds);

    /** @brief The line that the player decides for, or -1. */
    int32_t FindChoice(const MenuInput& Input) const;
    int32_t GetCount(void) const noexcept { return m_Count; }

private:
    struct Plate
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        std::array<tp::tanda::CompositionNode*, kMostLines> m_Lines = {};
        std::array<tp::tanda::CompositionNode*, kMostLines> m_Marks = {};
    };

    struct Place
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        std::array<Plate, kMostLines> m_Actions; // for one line, two and three
        tp::tanda::CompositionNode* m_pCount = nullptr;
        Plate m_Answers;
    };

    Plate CreatePlate(const tp::tanda::CompositionNode& Owner, const char* Layer, size_t Lines) const;

    /** @brief The plate whose lines can be chosen now. */
    const Plate& GetPlate(void) const noexcept;
    void Write(void) const;
    int32_t FindLineAt(float X, float Y) const;

    /** @brief -1 or 1 over the arrows beside the number, else 0. */
    int32_t FindCountStepAt(float X, float Y) const;

    const BookTools* m_pTools = nullptr;
    std::vector<Place> m_Places;
    int32_t m_Place = -1;
    std::vector<std::string> m_Lines;
    size_t m_Marked = 0;
    bool m_bHasCount = false;
    int32_t m_Count = 1;
    int32_t m_Most = 1;
    MenuRepeat m_Steps;
    MenuRepeat m_CountSteps;
};

/** @brief A text that can be longer than its page. */
class BookText
{
public:
    /**
     * @param Content the page with the text, its arrows and the bar beside it
     * @param Layer the composition with the text, which is cut at the page's edges
     */
    bool Create(const BookTools& Tools, const tp::tanda::CompositionNode& Content, const char* Layer, const char* Suffix);

    /** @brief Begins at the top. */
    void SetText(const std::string& Text);

    /** @param PageLines how many lines the triggers of a pad go on */
    void Move(const MenuInput& Input, float DeltaSeconds, int32_t PageLines);

    /** @brief Whether there is more than is seen. */
    bool CanMove(void) const noexcept { return m_LastFirst > 0; }

private:
    void Show(void) const;

    const BookTools* m_pTools = nullptr;
    const tp::tanda::CompositionNode* m_pContent = nullptr;
    std::string m_Suffix;
    tp::tanda::CompositionNode* m_pNode = nullptr;
    tp::tanda::TextNode* m_pText = nullptr;
    float m_LineHeight = 0.0f;
    int32_t m_Seen = 0; // lines
    int32_t m_Lines = 0;
    int32_t m_First = 0;     // the line at the top,
    int32_t m_LastFirst = 0; // and the last that can be there
    MenuRepeat m_Steps;
};

/** @brief The bars with the buttons' help that several tabs have. In 0x140508500 (read). */
namespace book_help
{

using Entry = ButtonHelp::Entry;
using Button = ButtonHelp::Button;
using Words = ButtonHelp::Words;

static constexpr Entry kTurn = { Button::LeftRight, Words::ChangePage };
static constexpr Entry kSelect = { Button::UpDown, Words::Select };
static constexpr Entry kConfirm = { Button::Decide, Words::Confirm };
static constexpr Entry kBack = { Button::Back, Words::Back };
static constexpr Entry kNumber = { Button::LeftRight, Words::ChangeNumber };

static constexpr Entry kList[] = { kTurn, kSelect, kConfirm, kBack };
static constexpr Entry kEmptyList[] = { kTurn, kBack };
static constexpr Entry kDialog[] = { kSelect, kConfirm, kBack };
static constexpr Entry kCount[] = { kSelect, kNumber, kConfirm, kBack };
static constexpr Entry kScroll[] = { kSelect, kBack };
static constexpr Entry kOnlyBack[] = { kBack };
static constexpr Entry kPage[] = { kTurn, kBack };

} // namespace book_help
