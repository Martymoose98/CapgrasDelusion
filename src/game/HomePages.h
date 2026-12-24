#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/BookParts.h"
#include "game/MenuInput.h"
#include "game/MenuRepeat.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @file
 * @brief The two pages that belong to the home menu itself: which magic lies on which button, and what the companions are to do. Both are
 * parts of the same picture, home_menu_all, whose markers bring them. The names of the classes are ours.
 */

/** @brief What a page tells the menu that it is on. */
enum class HomePageResult
{
    Stays,
    Back,   // to where the player came from
    Closes, // and the menu with it
};

/** @brief A button of these pages: a word with its shadow, and a circle round it while it is chosen. system_home_button_m, _l and _ll. */
class HomeRow
{
public:
    /** @param CircleLayer the place for the circle: circle_s, circle_m or circle_l */
    bool Create(const UiFont& Font, const tp::res::ResourcePack& Circles, const tp::tanda::CompositionNode& Owner, const char* Layer,
                const char* CircleLayer);

    void SetTexts(const std::string& Text, const std::string& Shadow) const;

    /** @brief The circle comes or goes. */
    void SetChosen(bool Value);
    void SetVisible(bool Value) const { m_pNode->SetVisible(Value); }
    void Play(const char* Marker) const { m_pNode->PlayMarker(Marker, true); }
    bool IsUnder(const MenuInput& Input) const;
    tp::tanda::CompositionNode* GetNode(void) const noexcept { return m_pNode; }

private:
    const UiFont* m_pFont = nullptr;
    tp::tanda::CompositionNode* m_pNode = nullptr;
    tp::tanda::CompositionNode* m_pCircle = nullptr;
    bool m_bIsChosen = false;
};

/** @brief A magic, or an art of fighting, that can lie on a button. */
struct HomeMagic
{
    int32_t m_Number; // 0 takes away what is there
    int32_t m_NameText;
    int32_t m_ShadowText;
    int32_t m_HelpText;

    /** @brief For a number that is none the row that takes away. In 0x1404D3C30 and 0x1404DDAB0 (read). */
    static const HomeMagic& Get(int32_t Number) noexcept;

    /** @brief Those that the player can choose now, and at the end the row that takes away. 0x1404D3C30 with 0x1404D35D0 (read). */
    static std::vector<int32_t> FindAll(void);
};

/** @brief What the button to this page is called: the word, and the one behind it. In 0x1404D76C0 (read). */
struct HomeMagicTitle
{
    int32_t m_Text;
    int32_t m_Shadow;

    /** @brief On the way to ending E it has another name until she knows more. */
    static HomeMagicTitle Get(void);
};

/**
 * @brief Four buttons with what lies on them, two on each side, and a list that opens beside them. In retail a part of the home menu
 * (0x1404D6710), and once more as a menu of its own, number 19 (0x1404A7050 and 0x1404A6800, read).
 */
class HomeMagicPage
{
public:
    /** @brief The four places: even ones are on the left, 2 and 3 above. The numbers are those of the save's slots. */
    static constexpr int32_t kSlots = 4;

    /** @param All home_menu_all; it and the files have to stay. @return false when something is missing */
    bool Create(const BookTools& Tools, const tp::res::ResourcePack& Circles, tp::tanda::CompositionNode& All);
    void Open(void);
    HomePageResult Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief Where a direction leads to; the same place if there is nothing. 0x1404A7E50 (read). */
    static int32_t FindNext(int32_t Slot, const MenuInput& Input) noexcept;

    /** @brief For one hand there are only the buttons of one side. 0x1404A8110 (read). @param PadLayout SystemSaveData's */
    static bool CanChange(int32_t Slot, uint8_t PadLayout) noexcept;

private:
    static constexpr int32_t kRowsSeen = 9;
    static constexpr int32_t kSides = 2;

    /** @brief The list on one side, with a line to each of its rows from each of the two buttons. */
    struct Side
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        std::array<HomeRow, kRowsSeen> m_Rows;
        std::array<std::array<tp::tanda::NodeBase*, kRowsSeen>, 2> m_Lines = {}; // of the lower and the upper button
        std::array<tp::tanda::CompositionNode*, 2> m_Arrows = {};
    };

    bool CreateSide(Side& Which, const char* Layer, const char* const (&LineNames)[2], const tp::res::ResourcePack& Circles);
    HomePageResult UpdateSlots(const MenuInput& Input);
    void UpdateList(const MenuInput& Input, float DeltaSeconds);
    void MoveTo(int32_t Slot);
    void OpenList(void);
    void CloseList(void);
    void WriteSlots(void) const;
    void WriteSigns(void);
    void WriteList(void);
    void ShowLines(void) const;
    void Dim(bool IsDimmed) const;
    Side& GetSide(void) noexcept { return m_Sides[static_cast<size_t>(m_Slot % kSides)]; }

    const BookTools* m_pTools = nullptr;
    tp::tanda::CompositionNode* m_pAll = nullptr;
    std::array<HomeRow, kSlots> m_Slots;
    std::array<tp::tanda::NodeBase*, kSlots> m_SlotLines = {};
    std::array<tp::tanda::CompositionNode*, kSlots> m_Signs = {};
    std::array<Side, kSides> m_Sides;
    std::vector<int32_t> m_Magics;
    int32_t m_Slot = 0;
    bool m_bIsInList = false;
    int32_t m_Cursor = 0;
    int32_t m_First = 0;
    uint32_t m_Revision = 0; // of the signs: another device has other ones
    MenuRepeat m_Steps;
};

/** @brief Whom to order, and then what. Parts of 0x1404D4F60, 0x1404D5B40, 0x1404D6030, 0x1404D6360 and 0x1404D7E40 (read). */
class HomeOrdersPage
{
public:
    /** @brief Whom one can order, by retail's numbers. */
    enum class Who : int32_t
    {
        Animal = 0,
        Soldiers = 1, // not built
        Kaine = 2,
        Emil = 3,
    };

    /** @brief Those who are there. */
    static std::vector<Who> FindAll(void);

    bool Create(const BookTools& Tools, const tp::res::ResourcePack& Circles, tp::tanda::CompositionNode& All);
    void Open(void);
    HomePageResult Update(const MenuInput& Input, float DeltaSeconds);

private:
    static constexpr size_t kMostPeople = 4;
    static constexpr size_t kMostOrders = 3;

    HomePageResult UpdatePeople(const MenuInput& Input, float DeltaSeconds);
    HomePageResult UpdateOrders(const MenuInput& Input, float DeltaSeconds);

    /** @brief A step with the keys, or the row under the pointer when it has moved. @return whether the player decides for the row */
    template <size_t Count>
    bool Move(std::array<HomeRow, Count>& Rows, size_t Used, size_t& Cursor, const MenuInput& Input, float DeltaSeconds);

    void OpenOrders(void);
    void ShowLines(void) const;
    void Give(void) const;
    size_t GetOrderCount(void) const noexcept { return GetWho() == Who::Animal ? 1 : kMostOrders; }
    Who GetWho(void) const noexcept { return m_People[m_Person]; }

    const BookTools* m_pTools = nullptr;
    tp::tanda::CompositionNode* m_pAll = nullptr;
    std::array<HomeRow, kMostPeople> m_PeopleRows;
    std::array<HomeRow, kMostOrders> m_OrderRows;
    std::array<tp::tanda::CompositionNode*, kMostOrders> m_Checks = {}; // beside the order that is in force
    std::array<tp::tanda::NodeBase*, kMostPeople> m_PeopleLines = {};
    std::array<std::array<tp::tanda::NodeBase*, kMostOrders>, kMostPeople> m_OrderLines = {};
    std::vector<Who> m_People;
    size_t m_Person = 0;
    size_t m_Order = 0;
    bool m_bIsInOrders = false;
    MenuRepeat m_Steps;
};
