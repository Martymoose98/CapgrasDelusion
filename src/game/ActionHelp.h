#pragma once

#include <memory>
#include <string>

#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The button and what it does now, in a corner of the picture: BattleKeyhelpActWidget in retail (0x140438F00 to 0x1404395C0), with
 * the object at +0x380 of 0x14277E230 (0x1400BF480 and 0x1400BF250, read). Not built: what the player can do with a thing in the hands or on
 * somebody's back, and the place for scenes.
 */
class ActionHelp
{
public:
    static ActionHelp& GetInstance(void);

    /** @param Battle and the font have to stay */
    void SetFiles(const tp::res::ResourcePack& Battle, const UiFont& Font);
    void Finalize(void) noexcept;

    /** @brief One frame: looks what the button does, the end of 0x14035D740 (read). */
    void Update(float DeltaSeconds);

    /** @brief Null while nothing of it is to be seen. */
    const tp::tanda::CompositionNode* GetRoot(void) const noexcept;

    /** @brief The text that it wants to show, 0 for none. For tests. */
    int32_t GetText(void) const noexcept { return m_Text; }

private:
    /** @brief A text of the common file, or 0. */
    static int32_t FindText(void);
    std::string MakeText(void) const;

    const UiFont* m_pFont = nullptr;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    int32_t m_Text = 0;
    bool m_bIsForPad = false;
};
