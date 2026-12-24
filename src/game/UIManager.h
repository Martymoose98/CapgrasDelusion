#pragma once

#include <array>
#include <cstdint>

class MenuScreen;

/**
 * @brief Opens the menus by their numbers, and knows which of them the scripts allow. Retail's object (0x14007DB30) does more: it holds the
 * fonts, the texts and all widgets. The class name is from the project's notes, not from type information.
 */
class UIManager
{
public:
    /** @brief The numbers of 0x140085BA0 (read), and which class each of them makes. */
    enum class Menu : int32_t
    {
        Title = 0,              // TitleMenuRootSequence
        Quick = 1,              // SystemShortRootSequence
        Home = 2,               // SystemHomeRootSequence
        Book = 3,               // WhiteBookRootSequence
        BookLost = 4,           // LostWhiteBookSequence
        BookBack = 5,           // ResurrectWhiteBookSequence
        Records = 6,            // RecordBookRootSequence
        Saveload = 7,           // SaveloadMenuRootSequence
        SystemSaveload = 8,     // SystemSaveloadMenuRootSequence
        Shop = 9,               // ShopMenuRootSequence
        LargeMap = 10,          // LargeMapRootSequence
        DebolMap = 11,          // DebolMapRootSequence
        NameInput = 12,         // NameInputRootSequence
        Options = 13,           // OptionMenuRootSequence
        GameOver = 14,          // GameOverRootSequence
        Travel = 15,            // WarpRootSequence
        MagicBack = 16,         // ResurrectMagicSequence
        SaveLost = 17,          // LostSaveDataSequence
        SaveBack = 18,          // ResurrectSaveDataSequence
        QuickMagic = 19,        // QuickMagicEditSequence
        Tutorials = 20,         // KaineTutorialSequence
        Licences = 21,          // LicenseRootSequence
        Credits = 22,           // ours: in retail they are no menu, but a task of their own
        Count = 23,
    };

    /**
     * @brief What scripts allow and forbid, _SnowMenuActive for one. The numbers are retail's; the names come from the buttons of the home
     * menu that ask for them (0x1404D76C0, read).
     */
    enum class Switch : int32_t
    {
        All = 0,
        Items = 1,
        Weapons = 2,
        Magic = 3,
        Book = 4,
        Orders = 5,    // for the companions
        Tutorials = 6, // on the way to ending E, in the place of Orders
        Count = 7,
    };

    static UIManager& GetInstance(void);

    /** @brief Who has a screen for a number says so once; it has to stay. */
    void Register(Menu Number, MenuScreen& Screen) noexcept;

    /** @brief One that is open already stays as it is; one that nobody has says so in the log. 0x140085BA0 and 0x140086170 (read). */
    void Open(Menu Number);
    void Close(Menu Number);

    /** @brief A number without a screen is ready, done and not open: whoever waits for it goes on. */
    bool IsReady(Menu Number) const noexcept;
    bool IsDone(Menu Number) const noexcept;
    bool IsOpen(Menu Number) const noexcept;
    bool IsAnyOpen(void) const noexcept { return CountOpen() > 0; }

    /** @brief 0x140087A00 and 0x1400864C0 (read). */
    void SetAllowed(Switch Which, bool Value) noexcept { m_IsAllowed[static_cast<size_t>(Which)] = Value; }
    bool IsAllowed(Switch Which) const noexcept { return m_IsAllowed[static_cast<size_t>(Which)]; }

    /** @brief Whether the player can open one now: not in a talk, a pause or another menu. A part of 0x1400854C0 (read). */
    bool CanPlayerOpen(void) const;

    /** @brief Who has registered for a number, or null. */
    MenuScreen* GetScreen(Menu Number) const noexcept { return m_Entries[static_cast<size_t>(Number)].m_pScreen; }

    /**
     * @brief All of the game stands still from the first menu that asks for it to the last that lets go: one of the player's menus may open
     * before the one before it is gone. Retail sets the same bits in each of them (0x1404D5970, read).
     */
    void HoldGame(bool IsHeld);

private:
    struct Entry
    {
        MenuScreen* m_pScreen = nullptr;
        bool m_bIsWanted = false; // from Open to Close; the task itself follows a frame later
        int32_t m_Priority = 0;   // of its task, since it was opened
    };

    int32_t CountOpen(void) const noexcept;

    std::array<Entry, static_cast<size_t>(Menu::Count)> m_Entries;
    int32_t m_HoldCount = 0;
    uint32_t m_PauseBefore = 0;
    std::array<bool, static_cast<size_t>(Switch::Count)> m_IsAllowed = { true, true, true, true, true, true, true }; // +0x89
};
