#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The bar at the top of the menus that says which button does what: a sign and its words, and so on. Every menu has its own here;
 * retail has one for all, a part of the fight's display (0x1400C0A30 with 0x1400C0550 and 0x140457D70, read).
 */
class ButtonHelp
{
public:
    static constexpr const char* kPackName = "ui/tanda/common/explanation";

    /** @brief The buttons by the pad's signs; on a keyboard the sign of the same place is shown. 0x1400C05FF (read). */
    enum class Button : uint32_t
    {
        Decide = 0,
        Back = 1,
        Stick = 8,
        LeftRight = 20,
        UpDown = 21,
    };

    /** @brief The words, of the texts that all maps share. */
    enum class Words : int32_t
    {
        Select = 11100000,
        Confirm = 11100100,
        ChangePage = 11100800,
        ChangeNumber = 11101000,
        Back = 11101400,
    };

    struct Entry
    {
        Button m_Button;
        Words m_Words;

        bool operator==(const Entry&) const = default;
    };

    /** @brief All three must outlive it. False when the PACK does not have it: then nothing is ever shown. */
    bool Create(const tp::res::ResourcePack& Pack, const UiFont& Font, const CTextDataMan& Texts);
    void Clear(void) noexcept;

    /** @brief It comes, or changes its words; the same ones again do nothing. */
    void Show(std::span<const Entry> Entries);
    void Hide(void);

    void Update(float DeltaSeconds);

    /** @brief Null when there is nothing to draw. */
    const tp::tanda::CompositionNode* GetRoot(void) const noexcept;

private:
    void Write(void);

    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    const UiFont* m_pFont = nullptr;
    const CTextDataMan* m_pTexts = nullptr;
    std::vector<Entry> m_Entries;
    uint32_t m_Revision = 0; // of the signs: another device has other ones
    bool m_bIsShown = false;
};
