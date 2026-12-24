#pragma once

#include <array>
#include <memory>
#include <span>

#include "game/AreaPicture.h"
#include "game/BookParts.h"
#include "game/QuestTable.h"
#include "game/WeaponPicture.h"
#include "game/WordDatabase.h"
#include "game/WorldMap.h"

/**
 * @brief One of the book's tabs. Its page is twice as high as the picture: what is chosen on the upper half is explained on the lower one,
 * and the whole book glides there. In retail each tab is a function of the menu (0x14050BD80, read); the class is ours.
 */
class BookTab
{
public:
    BookTab(void) = default;
    virtual ~BookTab(void) = default;

    BookTab(const BookTab&) = delete;
    BookTab& operator=(const BookTab&) = delete;

    /** @param Page the tab's own composition @param Base the book below it */
    bool Attach(const BookTools& Tools, tp::tanda::CompositionNode& Page, tp::tanda::CompositionNode& Base);

    /** @brief From its first list on, as the page turns to it. */
    virtual void Open(void) = 0;

    /** @brief A frame in which keys count. */
    virtual void Update(const MenuInput& Input, float DeltaSeconds) = 0;
    virtual std::span<const ButtonHelp::Entry> GetHelp(void) const = 0;

    /** @brief Whether the player may turn to another tab now, and whether going back closes the book. +0x8C of retail's menu (read). */
    virtual bool CanTurn(void) const = 0;
    virtual bool CanClose(void) const = 0;

    /** @brief What the box at the lower edge says; asked for again when the page has turned. */
    virtual void ShowBox(void) = 0;

    bool IsDown(void) const noexcept { return m_bIsDown; }
    bool IsGliding(void) const noexcept;

protected:
    virtual bool Create(void) = 0;

    const BookTools& GetTools(void) const noexcept { return *m_pTools; }
    tp::tanda::CompositionNode& GetPage(void) const noexcept { return *m_pPage; }

    /** @brief The book glides to the lower half or back, with its sound. 0x14051B6F0 (read at its callers). */
    void Glide(bool IsDown);

    /** @brief The composition with everything on the page. */
    tp::tanda::CompositionNode* FindContent(const char* Name) const;

private:
    const BookTools* m_pTools = nullptr;
    tp::tanda::CompositionNode* m_pPage = nullptr;
    tp::tanda::CompositionNode* m_pBase = nullptr;
    bool m_bIsDown = false;
};

/** @brief A tab that has a list of kinds, and for each of them a list of what is of that kind. */
class BookListTab : public BookTab
{
public:
    void Open(void) override;
    bool CanTurn(void) const override { return m_State == State::Kinds || m_State == State::Rows; }
    bool CanClose(void) const override { return m_State == State::Kinds; }
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;

protected:
    enum class State
    {
        Kinds,
        Rows,
        Dialog,
        Asks, // an information window
        Page, // the lower half
    };

    bool CreateLists(const char* Content);

    /** @brief The two lines over the lists. */
    virtual int32_t GetHeading(bool IsOverKinds) const = 0;
    virtual std::vector<BookRow> MakeKinds(void) const = 0;
    virtual std::vector<BookRow> MakeRows(size_t Kind) const = 0;

    /** @brief Kinds and rows: from one to the other and back. True when a row was chosen in this frame. */
    bool UpdateLists(const MenuInput& Input, float DeltaSeconds);
    void ShowKinds(void);
    void ShowRows(void);

    /** @brief The same row again, after something has changed. */
    void RefreshRows(void);

    State m_State = State::Kinds;
    tp::tanda::CompositionNode* m_pContent = nullptr;
    BookList m_Kinds;
    BookList m_Rows;
};

/** @brief 0x140507860 (read). */
class BookThings final : public BookListTab
{
public:
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    void ShowBox(void) override;

protected:
    bool Create(void) override;
    int32_t GetHeading(bool IsOverKinds) const override;
    std::vector<BookRow> MakeKinds(void) const override;
    std::vector<BookRow> MakeRows(size_t Kind) const override;

private:
    void OpenDialog(void);
    void UpdateDialog(const MenuInput& Input, float DeltaSeconds);
    void Leave(void);

    BookDialog m_Dialog;
    bool m_bCanUse = false; // the first line of the dialogue
};

/** @brief How the details of a weapon and its story are shown: the notes have the story, too. */
class BookWeaponPage
{
public:
    /** @param Content with the two compositions, or with one of them */
    bool Create(const BookTools& Tools, const tp::tanda::CompositionNode& Content);
    void ShowDetails(int32_t Weapon);
    void ShowStory(int32_t Weapon);
    void Hide(void) const;
    BookText& GetStory(void) noexcept { return m_Story; }

    /** @brief A weapon's values beside those of the one in the hand, for the box and for the details. In 0x1405065F0 (read). */
    static std::array<BookTools::Compared, 3> Compare(const BookTools& Tools, int32_t Weapon);

    static const char* GetIcon(const snow::WeaponSpec& Weapon) noexcept;

private:
    const BookTools* m_pTools = nullptr;
    tp::tanda::CompositionNode* m_pDetails = nullptr;
    tp::tanda::CompositionNode* m_pStoryPage = nullptr;
    tp::tanda::CompositionNode* m_pDetailsIcon = nullptr;
    tp::tanda::CompositionNode* m_pStoryIcon = nullptr;
    WeaponPicture m_DetailsPicture;
    WeaponPicture m_StoryPicture;
    BookText m_Story;
};

/** @brief 0x14050C220 (read). For each weapon that is still missing there is a row without a name. */
class BookWeapons final : public BookListTab
{
public:
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    void ShowBox(void) override;

    /** @brief The kinds of weapons, for the notes as well: all of them, then the three. Only the first as long as the boy plays. */
    static std::vector<BookRow> MakeWeaponKinds(const BookTools& Tools);

    /** @brief How many of the weapons that count the player has, in percent. 0x1405223E5 (read). */
    static int32_t GetShare(void);

protected:
    bool Create(void) override;
    int32_t GetHeading(bool IsOverKinds) const override;
    std::vector<BookRow> MakeKinds(void) const override { return MakeWeaponKinds(GetTools()); }
    std::vector<BookRow> MakeRows(size_t Kind) const override;

private:
    void UpdateDialog(const MenuInput& Input, float DeltaSeconds);

    BookDialog m_Dialog;
    BookWeaponPage m_Page;
    bool m_bShowsStory = false;
};

/** @brief 0x14050AC90 (read). */
class BookQuests final : public BookListTab
{
public:
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    void ShowBox(void) override;

protected:
    bool Create(void) override;
    int32_t GetHeading(bool IsOverKinds) const override;
    std::vector<BookRow> MakeKinds(void) const override;
    std::vector<BookRow> MakeRows(size_t Kind) const override;

private:
    /** @brief 0x1405260E0 (read), but for the colour of the last step. */
    void ShowQuest(int32_t Quest);
    void ShowNeeds(const QuestTable::Step& Last, QuestTable::State State) const;

    BookText m_Text;
    tp::tanda::CompositionNode* m_pTitleIcon = nullptr;
};

/** @brief 0x140509560 (read): the player's own numbers, words, papers, pages about playing, fish and stories. */
class BookNotes final : public BookListTab
{
public:
    void Open(void) override;
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    void ShowBox(void) override;

protected:
    bool Create(void) override;
    int32_t GetHeading(bool IsOverKinds) const override;
    std::vector<BookRow> MakeKinds(void) const override;
    std::vector<BookRow> MakeRows(size_t Kind) const override;

private:
    /** @brief The kinds of notes, by retail's numbers. */
    enum class Kind : int32_t
    {
        Status = 0,
        Words = 1,
        Documents = 2,
        Tutorials = 3,
        Fish = 4,
        Stories = 5,
    };

    Kind GetKind(void) const noexcept { return static_cast<Kind>(m_Kinds.GetCursor()); }

    std::vector<BookRow> MakeWords(void) const;
    std::vector<BookRow> MakeDocuments(void) const;
    std::vector<BookRow> MakeTutorials(size_t Which) const;
    std::vector<BookRow> MakeFish(void) const;
    std::vector<BookRow> MakeStories(size_t WeaponKind) const;

    /** @brief The lower half with a list. */
    void OpenList(std::vector<BookRow> Rows);

    /** @brief Which of the parts of the lower half is seen. */
    enum class Part
    {
        Status,
        ShortList, // with a line for the share below it
        LongList,
        Text,
        Story,
    };

    void ShowPart(Part Which);
    BookList& GetLowerList(void) noexcept { return m_Part == Part::ShortList ? m_ShortList : m_LongList; }
    void ShowStatus(void);
    void OpenDetail(void);
    void UpdatePage(const MenuInput& Input, float DeltaSeconds);

    BookList m_ShortList;
    BookList m_LongList;
    BookText m_Text;
    BookWeaponPage m_Story;
    Part m_Part = Part::Status;
    bool m_bIsDetail = false; // below a list of the lower half: a page about playing, or a story
};

/** @brief 0x14050D0C0 (read): the two words of each magic, weapon and art of fighting. */
class BookWords final : public BookTab
{
public:
    void Open(void) override;
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    bool CanTurn(void) const override { return m_State == State::Kinds || m_State == State::Rows; }
    bool CanClose(void) const override { return m_State == State::Kinds; }
    void ShowBox(void) override;

protected:
    bool Create(void) override;

private:
    enum class State
    {
        Kinds,
        Rows,
        Line,  // one of the three parts of a target's line
        Words, // the list below a word
        Menu,  // the list below the name
        Asks,
    };

    /** @brief What stands in each of the three parts, from left to right: it goes by the language. */
    enum class Part : int32_t
    {
        Before = 0,
        Behind = 1,
        Name = 2,
    };

    static constexpr size_t kParts = 3;
    static constexpr size_t kLines = 5; // of targets that are seen at a time

    /** @brief A plate with a list of words, or with what can be done. */
    struct Plate
    {
        static constexpr size_t kMostRows = 6;

        tp::tanda::CompositionNode* m_pNode = nullptr;
        std::array<tp::tanda::CompositionNode*, kMostRows> m_Rows = {};
        std::array<tp::tanda::CompositionNode*, kMostRows> m_Lines = {};
        std::array<tp::tanda::CompositionNode*, kMostRows> m_Checks = {};
    };

    /** @brief The line of a target while its words are changed. */
    struct Line
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        std::array<tp::tanda::CompositionNode*, kParts> m_Parts = {};
        std::array<tp::tanda::CompositionNode*, kParts> m_Marks = {};
        tp::tanda::CompositionNode* m_pIcon = nullptr;
    };

    Plate CreatePlate(const tp::tanda::CompositionNode& Owner, const char* Layer) const;
    Part GetPart(size_t Column) const noexcept;
    const Plate& GetPlate(void) const noexcept;
    void ShowKinds(void);
    void ShowRows(int32_t Cursor);
    std::vector<BookRow> MakeRows(void) const;

    /** @brief The picture for what a target is. 0x14051ED90 (read at its callers). */
    void ShowPicture(void) const;
    void OpenLine(void);
    void WriteLine(void) const;
    void CloseLine(void);
    void OpenPlate(void);
    void WritePlate(void) const;
    void ClosePlate(void);
    void UpdatePlate(const MenuInput& Input, float DeltaSeconds);
    void ChooseWord(void);
    void ChooseAction(void);
    void ShowEffects(void) const;
    int32_t FindPlateRowAt(float X, float Y) const;

    State m_State = State::Kinds;
    tp::tanda::CompositionNode* m_pContent = nullptr;
    BookList m_Kinds;
    BookList m_Rows;
    std::vector<WordTarget> m_Targets;
    std::array<Line, kLines> m_LinePlaces;
    std::array<Plate, kParts> m_WordPlates;                     // below each part, for words,
    std::array<std::array<Plate, kLines>, kParts> m_MenuPlates; // and for what can be done, at each line
    size_t m_Column = 0;
    std::vector<int32_t> m_Choices; // words, or texts of what can be done
    int32_t m_Choice = 0;
    int32_t m_FirstChoice = 0;
    MenuRepeat m_Steps;
};

/** @brief 0x1405090C0 (read): the place where the player is, and below it the map of the world. */
class BookMaps final : public BookTab
{
public:
    void Open(void) override;
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override;
    bool CanTurn(void) const override { return !IsDown(); }
    bool CanClose(void) const override { return !IsDown(); }
    void ShowBox(void) override { GetTools().HideBox(); }

protected:
    bool Create(void) override;

private:
    static constexpr size_t kSpots = 12;

    /** @brief A sign that both the list and the map have; the numbers are retail's (0x14052BFF0). */
    struct Spot
    {
        int32_t m_Sign;
        std::string m_Name;
    };

    struct SpotList
    {
        std::array<tp::tanda::CompositionNode*, kSpots> m_Rows = {};
        std::array<tp::tanda::CompositionNode*, kSpots> m_Lines = {};
        std::vector<Spot> m_Spots;
        int32_t m_Cursor = 0;
        MenuRepeat m_Steps;
    };

    bool CreateList(const char* Layer, SpotList& New) const;
    void ShowList(const SpotList& Shown) const;
    bool Move(SpotList& Shown, const MenuInput& Input, float DeltaSeconds);
    int32_t FindSpotAt(const SpotList& Shown, float X, float Y) const;

    tp::tanda::CompositionNode* m_pContent = nullptr;
    SpotList m_Local;
    SpotList m_World;
    AreaPicture m_Picture; // of the place
    WorldMap m_WorldMap;
    bool m_bHasPicture = false;
};

/** @brief The last page: five pieces that come one after the other. The end of 0x14050BD80 (read). */
class BookFragments final : public BookTab
{
public:
    void Open(void) override;
    void Update(const MenuInput& Input, float DeltaSeconds) override;
    std::span<const ButtonHelp::Entry> GetHelp(void) const override { return book_help::kEmptyList; }
    bool CanTurn(void) const override { return true; }
    bool CanClose(void) const override { return true; }
    void ShowBox(void) override { GetTools().HideBox(); }

protected:
    bool Create(void) override;

private:
    void ShowFragment(size_t Which, bool IsShown) const;

    tp::tanda::CompositionNode* m_pContent = nullptr;
    int32_t m_Next = 0; // the place that is looked at
};

static constexpr size_t kBookTabs = 7;

/** @brief All of them, by the numbers of WhiteBookScreen::Tab. */
std::array<std::unique_ptr<BookTab>, kBookTabs> MakeBookTabs(void);
