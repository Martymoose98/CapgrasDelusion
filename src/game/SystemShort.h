#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/MenuRepeat.h"

/** @brief Its sounds, by the numbers of 0x1403CAA30. In 0x1404CDF10 (read). */
enum class QuickSound : uint32_t
{
    Step = 4, // 0x1404CAF00 (read)
    Done = 2,
    Refused = 8,
    TakeWeapon = 42,
};

/** @brief A row of the list. */
struct QuickRow
{
    int32_t m_Number;  // of the thing, or of the weapon
    bool m_bIsInHand;  // the weapon that is chosen has a mark
};

/** @brief What the quick menu asks of its picture. Ours, so that a test can do without one. */
class SystemShortView
{
public:
    static constexpr int32_t kRows = 10; // that are seen at a time

    virtual ~SystemShortView(void) = default;

    virtual void Open(void) = 0;
    virtual void Close(void) = 0;
    virtual bool IsOpened(void) const = 0;
    virtual bool IsGone(void) const = 0;

    /** @param First the row of the list that stands at the top @param HasMore whether there are others above and below */
    virtual void ShowRows(std::span<const QuickRow> Rows, int32_t First) = 0;

    /** @brief The page on the right side, and the mark on the row. @param Place from the top, among those that are seen */
    virtual void ShowCursor(int32_t Place, const QuickRow& Row) = 0;

    /** @brief The place under the pointer, or -1. */
    virtual int32_t FindPlaceAt(float X, float Y) const = 0;
    virtual void PlaySe(QuickSound Sound) = 0;

    /** @brief Uses the thing, or takes the weapon. False if that would do nothing. */
    virtual bool Take(const QuickRow& Row) = 0;
};

/**
 * @brief The list of things or weapons over the game. Class name from RTTI (vtable 0x140BF8BA8). What is chosen is used at once, and the
 * list closes; what cannot be used is refused (0x1404CDF10, read).
 */
class SystemShortRootSequence
{
public:
    explicit SystemShortRootSequence(SystemShortView& View) noexcept : m_View(View) {}

    /** @param Cursor where the mark was the last time; a list of weapons begins at the one in the hand */
    void Start(std::vector<QuickRow> Rows, int32_t Cursor = 0);
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief Whether the button that has opened it was pressed once more: then it closes. In 0x1404CDF10 (read), for keys alone. */
    void SetOwnButton(std::optional<size_t> QuickList) noexcept { m_OwnButton = QuickList; }

    bool IsDone(void) const noexcept { return m_State == State::Gone; }
    bool IsListening(void) const noexcept { return m_State == State::Waits; }
    int32_t GetCursor(void) const noexcept { return m_Cursor; }

private:
    enum class State
    {
        Opens,
        Waits,
        Closes,
        Gone,
    };

    /** @brief The list goes on at the other end. */
    void Move(int32_t Cursor);
    void Close(void);

    SystemShortView& m_View;
    std::vector<QuickRow> m_Rows;
    State m_State = State::Gone;
    int32_t m_Cursor = 0;
    int32_t m_First = 0;
    std::optional<size_t> m_OwnButton; // of MenuInput::m_QuickLists
    MenuRepeat m_Steps;
};
