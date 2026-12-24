#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/MenuRepeat.h"
#include "game/ShopRegister.h"

/** @brief Its sounds, by the numbers of 0x1403CAA30 (read). */
enum class ShopSound : uint32_t
{
    Step = 5,
    Count = 6,
    Back = 7,
    Refused = 8,
    Choose = 10,
    Money = 23,
};

/** @brief What the player does in a shop, and at once the button for it. +0x08 of the shop that is open. */
enum class ShopMode : int32_t
{
    Buy = 0,
    Sell = 1,
    Forge = 2, // a shop of the other kind has this in the place of both
};

/** @brief A thing in the list, and how many of it are chosen. For a weapon that can be made better the price is that of the next level. */
struct ShopRow
{
    int32_t m_Item;
    int32_t m_Price;
    int32_t m_Owned;
    int32_t m_Most; // that can be chosen
    int32_t m_Count = 0;
};

/** @brief What the menu of a shop asks of its picture. Ours, so that a test can do without one. */
class ShopMenuView
{
public:
    static constexpr int32_t kRows = 8;    // that are seen at a time
    static constexpr int32_t kButtons = 3; // buy, sell and leave
    static constexpr int32_t kAnswers = 2; // yes and no

    virtual ~ShopMenuView(void) = default;

    virtual void Open(int32_t Title, bool MakesWeapons) = 0;
    virtual void Close(void) = 0;
    virtual bool IsOpened(void) const = 0;
    virtual bool IsGone(void) const = 0;

    /** @brief The buttons with the marked one, or none of them. */
    virtual void ShowButtons(std::optional<int32_t> Marked) = 0;

    /** @brief The list comes or goes. */
    virtual void OpenList(ShopMode Mode) = 0;
    virtual void CloseList(void) = 0;

    /** @param First the row that stands at the top @param Marked the row of the cursor @param Sum of all that is chosen */
    virtual void ShowRows(ShopMode Mode, std::span<const ShopRow> Rows, int32_t First, int32_t Marked, int32_t Sum) = 0;

    /** @brief A text says in the place of the explanation that this cannot be done now. 0x1404C68F0 (read). */
    virtual void ShowRefusal(void) = 0;

    /** @brief The question with the marked answer, or none. */
    virtual void ShowQuestion(ShopMode Mode, std::optional<int32_t> Marked) = 0;

    /** @brief What is under the pointer, or -1. */
    virtual int32_t FindButtonAt(float X, float Y) const = 0;
    virtual int32_t FindPlaceAt(float X, float Y) const = 0;
    virtual int32_t FindAnswerAt(float X, float Y) const = 0;

    /** @brief The two arrows beside the count of the marked row: -1, 1, or 0 for neither. */
    virtual int32_t FindCountArrowAt(float X, float Y) const = 0;

    /** @brief The button under the list, which is only there for the mouse. */
    virtual bool IsConfirmAt(float X, float Y) const = 0;
    virtual void PlaySe(ShopSound Sound) = 0;

    /** @brief A window says that a weapon has another level now, and the player closes it. 0x1404C00C0 (read). */
    virtual void ShowForged(int32_t Item, int32_t OldLevel) = 0;
    virtual bool IsForgedShown(void) const = 0;
};

/**
 * @brief The menu in which things are bought and sold, or weapons made better. Class name from RTTI (vtable 0x140BF59E0; 0x1404C0CB0 and
 * its states, read).
 */
class ShopMenuRootSequence
{
public:
    explicit ShopMenuRootSequence(ShopMenuView& View) noexcept : m_View(View) {}

    /** @brief What is on sale: not what the player has for good already. 0x1400D0B70 (read). */
    static std::vector<ShopRow> MakeRowsToBuy(const ShopRegister::Shop& Shop);

    /** @brief What of the player's things has a price; at the shop's own rate if it sells them too. 0x1400D0880 (read). */
    static std::vector<ShopRow> MakeRowsToSell(const ShopRegister::Shop& Shop);

    /** @brief The player's weapons that have a level left. 0x1400CF1D0 (read). */
    static std::vector<ShopRow> MakeRowsToForge(void);

    /** @brief Whether the money and the materials for the next level are there. 0x1403B4ED0 (read). */
    static bool CanForge(const ShopRow& Row);

    void Start(const ShopRegister::Shop& Shop);
    void Update(const MenuInput& Input, float DeltaSeconds);

    bool IsDone(void) const noexcept { return m_State == State::Gone; }

    /** @brief Whether a key would count now. */
    bool IsListening(void) const noexcept
    {
        return m_Wait <= 0.0f && (m_State == State::Selects || m_State == State::Lists || m_State == State::Asks);
    }

private:
    /** @brief +0x420, with other numbers. */
    enum class State
    {
        Opens,
        Selects,
        Lists,
        Asks,
        Tells, // that a weapon is better now
        Closes,
        Gone,
    };

    void UpdateButtons(const MenuInput& Input, float DeltaSeconds);
    void UpdateList(const MenuInput& Input, float DeltaSeconds);
    void UpdateQuestion(const MenuInput& Input, float DeltaSeconds);

    void Choose(ShopMode Mode);
    void Move(int32_t Cursor);

    /** @brief How many of the marked thing fit into the bag and can be paid beside the others. 0x1400CFCC0 (read). */
    int32_t GetMostNow(void) const noexcept;

    /**
     * @brief One more or one less of the marked thing: beyond the most it is none again, and below none the most. 0x1400CFBB0, 0x1400CF5E0
     * and 0x1400CF9D0 (read). False if that changes nothing.
     */
    bool ChangeCount(int32_t Step);
    int32_t GetSum(void) const noexcept;

    std::vector<ShopRow> MakeRows(void) const;

    /** @brief The money and the things change hands. In 0x1404C2520 (read). */
    void Trade(void);

    /** @brief The marked weapon has the next level. 0x1400CEB10 (read). */
    void Forge(void);
    void LeaveQuestion(void);
    void Leave(void);
    void ShowRows(void);

    ShopMenuView& m_View;
    ShopRegister::Shop m_Shop;
    State m_State = State::Gone;
    ShopMode m_Mode = ShopMode::Buy;
    std::vector<ShopRow> m_Rows;
    MenuRepeat m_Steps;
    MenuRepeat m_Counts;
    int32_t m_Button = 0;
    int32_t m_Cursor = 0;
    int32_t m_First = 0;
    int32_t m_Answer = 0;
    bool m_bHasForged = false;
    float m_Wait = 0.0f; // +0x434: so long nothing counts
};
