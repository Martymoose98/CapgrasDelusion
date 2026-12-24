#pragma once

#include <cstddef>

#include "game/BookParts.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The picture of five pieces that lie together, each with a name beside it. The last page of the book has it, and one of the papers.
 * white_book_key_content in retail (0x14050FBE0, 0x14051C760, 0x140532700 and 0x14052DC90, read).
 */
class FragmentPicture
{
public:
    static constexpr const char* kComposition = "menu_key"; // in the book's file
    static constexpr size_t kCount = 5;

    /** @param pContent the picture; null when it is not there. @return whether it is */
    bool Create(const BookTools& Tools, tp::tanda::CompositionNode* pContent);
    void SetShown(size_t Which, bool IsShown) const;

    /** @brief One of them comes. */
    void PlayFirst(size_t Which) const;

    /** @brief They lie still. */
    void Rest(void) const { m_pContent->PlayMarker("show"); }
    bool IsAtRest(void) const noexcept { return m_pContent->IsAtMarker("show"); }

private:
    tp::tanda::CompositionNode* m_pContent = nullptr;
};
