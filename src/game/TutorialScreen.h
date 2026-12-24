#pragma once

#include <cstdint>

#include "game/BookParts.h"
#include "game/TandaScreen.h"

/**
 * @brief Menu number 20: on the way to ending E there is no book, and the pages about playing have a menu of their own: kinds, the pages of
 * one, and a page. KaineTutorialSequence in retail (0x140469860, 0x140469BD0, 0x14046A2F0 and 0x14046A5C0, read).
 */
class TutorialScreen final : public TandaScreen
{
public:
    using TandaScreen::TandaScreen;

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;

private:
    enum class State
    {
        Kinds,
        Pages,
        Text,
    };

    std::vector<BookRow> MakePages(void) const;
    void OpenPages(void);
    void OpenText(void);
    void ShowHelp(int32_t Text);

    tp::tanda::CompositionNode* m_pMenu = nullptr;
    const tp::tanda::CompositionNode* m_pPage = nullptr; // of the text
    BookList m_Kinds;
    BookList m_Pages;
    BookText m_Text;
    State m_State = State::Kinds;
};
