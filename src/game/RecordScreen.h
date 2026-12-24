#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/FragmentPicture.h"
#include "game/MenuParams.h"
#include "game/MenuRepeat.h"
#include "game/TandaScreen.h"

/**
 * @brief Menu number 6: a letter, a page of a report or another paper, over the game or over the book. RecordBookRootSequence in retail
 * (0x1404AB290, 0x1404AB920, 0x1404ABF50, 0x1404AC430 and 0x1404AC650, read). Not built: what the player's figure does meanwhile (messages
 * 1004 and 1005).
 */
class RecordScreen final : public TandaScreen
{
public:
    /** @brief What is shown, and how: RecordBookContext. */
    struct Request
    {
        int32_t m_Item = -1;           // the thing that the paper is,
        std::string m_Picture;         // or its name
        bool m_bHasBackground = true;  // the dark of the menus behind it
        bool m_bWaitsForPlayer = true; // the game stands still until the player has read it; else a script closes it
        bool m_bIsFromBook = false;
        int32_t m_OpenSound = -1; // -1 for none
        int32_t m_CloseSound = -1;
    };

    using TandaScreen::TandaScreen;

    /** @brief To be set before it is shown. */
    void SetRequest(Request What) { m_Request = std::move(What); }

    bool IsForPlayer(void) const noexcept { return m_Request.m_bWaitsForPlayer; }

    /** @brief The script or the player has seen it. */
    void End(void);

    /** @brief One of the pictures that moves by itself has not come to its end yet. 0x1404AC5F0 (read). */
    bool IsMoving(void) const noexcept;

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool HoldsGame(void) const override { return m_Request.m_bWaitsForPlayer && !m_Request.m_bIsFromBook; }
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;

private:
    /** @brief What is on a paper. +0x60 of the menu (read). */
    enum class Kind : int32_t
    {
        Letter = 0,
        Log = 1,
        Report = 2,
        FlashLog = 3,    // these two move by themselves
        FlashReport = 4, //
        Fragments = 5,
    };

    struct Look;

    static const Look& GetLook(Kind Which) noexcept;
    const MenuParams::Document* FindDocument(void) const noexcept;

    /** @brief A text that can be longer than the paper: 0x1404AD700, and its like for the other two kinds (read). */
    bool CreateText(const Look& How, const std::string& Text);
    void Scroll(int32_t Step);
    void ShowArrows(void) const;

    Request m_Request;
    Kind m_Kind = Kind::Letter;
    tp::tanda::CompositionNode* m_pPaper = nullptr;
    tp::tanda::NodeBase* m_pText = nullptr;                   // none for a paper without a text that moves
    std::array<tp::tanda::CompositionNode*, 2> m_Arrows = {}; // up and down
    int32_t m_First = 0;                                      // the line at the top,
    int32_t m_LastFirst = 0;                                  // and the last that can be there
    MenuRepeat m_Steps{ 0.3f, 0.1f };
    FragmentPicture m_Fragments;
    float m_Seconds = 0.0f; // since it opened
};
