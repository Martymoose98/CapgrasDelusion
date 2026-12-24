#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "game/HomePages.h"
#include "game/MenuInput.h"

/** @brief The four buttons of the home menu, each where its direction is. The numbers are retail's (0x1404DCD10). */
enum class HomeButton : int32_t
{
    Up = 0,
    Left = 1,
    Right = 2,
    Down = 3,
    Count = 4,
};

/** @brief What is behind a button. */
enum class HomeEntry : int32_t
{
    Items,
    Weapons,
    Options,
    Orders,
    Magic,
    Book,
    Tutorials,
};

/** @brief Its sounds, by the numbers of 0x1403CAA30. */
enum class HomeSound : uint32_t
{
    OpenBook = 2,
    OpenOptions = 4,
    Refused = 8,
    Choose = 10,
    Close = 16,
};

/** @brief How a button looks: the markers of its composition. */
enum class HomeLook : int32_t
{
    Normal,
    Chosen,
    Refused,
};

/** @brief What the home menu asks of its picture. Ours, so that a test can do without one. */
class SystemHomeView
{
public:
    virtual ~SystemHomeView(void) = default;

    /** @brief The background, and the page on it. */
    virtual void Open(void) = 0;

    /** @brief The buttons and all that is written go, and the background stays. */
    virtual void HidePage(void) = 0;
    virtual void ShowPage(void) = 0;
    virtual void Close(void) = 0;
    virtual bool IsOpened(void) const = 0;
    virtual bool IsGone(void) const = 0;
    virtual void SetButtonLook(HomeButton Button, HomeLook Look) = 0;

    /** @brief The button under the pointer, whose place is 0 to 1 over the picture. */
    virtual std::optional<HomeButton> FindButtonAt(float X, float Y) const = 0;
    virtual void PlaySe(HomeSound Sound) = 0;

    /** @brief One of the pages that belong to this menu, magic or orders, and a frame of it. Going back, it goes by itself. */
    virtual void OpenInner(HomeEntry Which) = 0;
    virtual HomePageResult UpdateInner(const MenuInput& Input, float DeltaSeconds) = 0;
};

/**
 * @brief The menu that the player's button opens. Class name from RTTI (vtable 0x140BFEA98). No cursor goes over its four buttons: a
 * direction opens what is there at once (0x1404D4F60, read). What is behind them are menus of their own; whoever has opened this one asks
 * for GetChoice() and opens them. Behind the lists of things and weapons this one stays as their background, and closes with them
 * (0x1404D7480, read). Behind the options it stays too, but after them it is there again (0x1404D5840 and 0x1404D4890, read). Magic on the
 * buttons and the orders are pages of this menu itself.
 */
class SystemHomeRootSequence
{
public:
    struct Offer
    {
        HomeEntry m_Entry;
        bool m_bCanUse;
    };

    using Offers = std::array<Offer, static_cast<size_t>(HomeButton::Count)>;

    /**
     * @brief What the buttons are for. 0x1404D76C0 (read).
     * @param HasBook then magic and the book are there, in the place of the things and the weapons
     * @param HasItems whether the player has anything that can be used
     * @param IsKaine on the way to ending E: pages about playing in the place of the orders, and things in that of the book
     */
    static Offers MakeOffers(bool HasBook, bool HasItems, bool IsKaine = false);

    explicit SystemHomeRootSequence(SystemHomeView& View) noexcept : m_View(View) {}

    void Start(const Offers& Given);
    void Update(const MenuInput& Input, float DeltaSeconds = 0.0f);

    /** @brief Nothing of it is seen any more. */
    bool IsDone(void) const noexcept { return m_State == State::Gone; }

    /** @brief It waits behind what was chosen, until it goes with it or is there again. */
    bool IsBehind(void) const noexcept { return m_State == State::Behind; }
    void GoOn(void);
    void Return(void);

    /** @brief Whether a direction would count now. */
    bool IsListening(void) const noexcept { return m_State == State::Waits || m_State == State::Inner; }

    /** @brief What the player has chosen; nothing if they have closed it. */
    std::optional<HomeEntry> GetChoice(void) const noexcept { return m_Choice; }

private:
    enum class State
    {
        Opens,
        Waits,
        Inner, // on one of its pages
        Behind,
        Closes,
        Gone,
    };

    static std::optional<HomeButton> FindDirection(const MenuInput& Input) noexcept;

    /** @brief A part of 0x1404D4F60 (read). */
    void Choose(HomeButton Button);
    void ShowButtons(void);
    void Close(void);

    SystemHomeView& m_View;
    Offers m_Offers = {};
    State m_State = State::Gone;
    std::optional<HomeEntry> m_Choice;
};
