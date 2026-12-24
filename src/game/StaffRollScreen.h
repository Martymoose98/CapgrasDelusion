#pragma once

#include <cstddef>
#include <vector>

#include "game/EventCaptionBoardWidget.h"
#include "game/StaffRoll.h"
#include "game/TandaScreen.h"

/**
 * @brief The credits on the screen: BasicEndRollWidget and FalseEndRollWidget in retail (0x140BC3A50 and 0x140BC3AB8), over which the task
 * of the credits lies. Scripts and the options open it as if it were a menu.
 */
class StaffRollScreen final : public TandaScreen
{
public:
    /** @brief What is rolled, and for whom. */
    struct Order
    {
        StaffRoll::List m_List = StaffRoll::List::EndingA;
        float m_Seconds = 0.0f;
        bool m_bShowsTitle = false; // the title of the game comes before it
        bool m_bIsForOptions = false; // the player can end it, and it comes and goes by itself
        bool m_bUpdatesSkip = false;  // no game runs that would do it
        uint32_t m_Music = 0;         // for the options; the scripts have it played themselves
    };

    using TandaScreen::TandaScreen;

    /** @brief To be set before it is shown. */
    void SetOrder(const Order& What) noexcept { m_Order = What; }

    /** @brief Whether the player can end them. */
    bool IsForPlayer(void) const noexcept { return m_Order.m_bIsForOptions; }

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool HoldsGame(void) const override { return false; }
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;
    tp::tanda::CompositionNode* GetWindow(void) const override { return m_Board.GetRoot(); }

private:
    enum class Step
    {
        Comes, // the white, for the options only
        Shows, // the title
        Rolls,
        Goes,
    };

    struct Place
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        float m_Y = 0.0f; // where the picture has it
        std::optional<size_t> m_Row;
    };

    bool LoadRows(std::vector<std::string>& Rows) const;
    void ShowRows(void);
    void BeginRolling(void);

    Order m_Order;
    StaffRoll m_Roll;
    Step m_Step = Step::Rolls;
    float m_StepSeconds = 0.0f;
    tp::tanda::CompositionNode* m_pPicture = nullptr;
    tp::tanda::CompositionNode* m_pTitle = nullptr;
    std::vector<Place> m_Places;
    EventCaptionBoardWidget m_Board; // the note that says how to end it
};
