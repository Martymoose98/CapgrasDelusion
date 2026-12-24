#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "game/InfoWindow.h"
#include "game/MenuRepeat.h"
#include "game/TandaScreen.h"
#include "game/WindowInfoWidget.h"
#include "game/WorldMap.h"

/**
 * @brief Menu number 15: the page of the book with the map of the world, and beside it the harbours or the wells to which the player can go
 * from here. WarpRootSequence in retail (vtable 0x140C09220): 0x1404F3EB0, 0x1404F43B0 and 0x1404F4590 (read). Travelling itself is not
 * here: the menu only says where to.
 */
class TravelScreen final : public TandaScreen
{
public:
    /** @brief A place that is to be had, or where the player is. */
    struct Place
    {
        int32_t m_Number = 0; // FlagPoint's
        int32_t m_NameText = 0;
    };

    /** @brief The kinds of FlagPoint that this menu is for. */
    static constexpr uint32_t kPlaces = 1; // on foot
    static constexpr uint32_t kHarbours = 2;
    static constexpr uint32_t kWells = 3;

    explicit TravelScreen(const InputManager& Input);

    /** @brief To be set before it is shown. Only the first five others count, as in retail. */
    void SetPlaces(uint32_t Kind, const Place& Here, std::vector<Place> Others);

    /** @brief The number of the place that the player wants to go to; nothing when it is over without one. */
    std::optional<int32_t> GetChosen(void) const noexcept { return m_Chosen; }

    /** @brief Which harbour or well on the map a place is; nothing for the others. 0x1404F4250 (read). */
    static std::optional<size_t> FindSign(int32_t Number) noexcept;

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;
    tp::tanda::CompositionNode* GetWindow(void) const override { return m_WindowWidget.GetRoot(); }

private:
    static constexpr size_t kLines = 7; // the name of this place, an empty one, and up to five others
    static constexpr size_t kFirstOther = 2;
    static constexpr size_t kMostOthers = kLines - kFirstOther;

    struct Line
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pMark = nullptr;
    };

    bool CreateList(void);
    void Show(void);
    void Ask(void);
    int32_t FindLineAt(float X, float Y) const;

    uint32_t m_Kind = kHarbours;
    Place m_Here;
    std::vector<Place> m_Others;
    std::optional<int32_t> m_Chosen;

    tp::tanda::CompositionNode* m_pBook = nullptr;
    tp::tanda::CompositionNode* m_pPage = nullptr;
    tp::tanda::CompositionNode* m_pContent = nullptr;
    std::array<Line, kLines> m_Lines;
    WorldMap m_Map;
    size_t m_Cursor = 0; // among the others
    MenuRepeat m_Steps;
    InfoWindowTexts m_WindowTexts;
    WindowInfoWidget m_WindowWidget;
    InfoWindow m_Window;
    bool m_bAsks = false;
};
