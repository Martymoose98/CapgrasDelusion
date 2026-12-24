#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/InfoWindow.h"
#include "game/UiFont.h"
#include "game/WindowInfoWidget.h"

/**
 * @brief The information windows while a map is played: hints, questions, what the player has got. The game stands still meanwhile, and
 * what the player chooses calls the script or leads to the next window. Retail has one object for this and for the title's (0x144B24AA0);
 * the name is ours.
 */
class MapInfoWindow
{
public:
    static MapInfoWindow& GetInstance(void);

    /** @brief The PACKs must stay until Finalize. */
    void SetFiles(const WindowInfoWidget::Files& Pictures, const tp::res::ResourcePack& Texts, TextLanguage Language);
    void Finalize(void);

    /**
     * @brief 0x14045F640 (read).
     * @param Parameters what the tags of the text stand for, in their order: the number of a thing and how many of it, for example
     * @return false when there is no such text
     */
    bool Open(int32_t Number, std::span<const int32_t> Parameters = {});

    /** @brief The same with a sound: 0x13 for something new, 0x17 for money. */
    bool OpenWithSound(int32_t Number, std::span<const int32_t> Parameters, uint32_t Sound);
    bool IsOpen(void) const noexcept { return m_bIsHeld; }

    /** @brief What the player chose last, counted from 0; InfoWindow::kNoChoice if there was nothing to choose. 0x14045F630 (read). */
    int32_t GetLastChoice(void) const noexcept { return m_Window.GetChoice(); }

    /** @brief A text as this window would show it, for the menus that show it on a page of their own. */
    std::optional<InfoWindowText> FindText(int32_t Number) const { return m_Texts.Find(static_cast<uint32_t>(Number)); }

    /**
     * @brief The parameters stay for the windows that come without any, until somebody forgets them; there are 16 at most. 0x1400DA940 and
     * 0x1400DA960 (read).
     */
    void AddParameter(int32_t Value);
    void ClearParameters(void) noexcept { m_Parameters.clear(); }

    /** @brief 0x14045FBC0 (read). */
    void Close(void);
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief The picture, or null. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Widget.GetRoot(); }

private:
    MapInfoWindow(void);

    void Answer(void);
    void Release(void);

    InfoWindowTexts m_Texts;
    WindowInfoWidget m_Widget;
    InfoWindow m_Window;
    InfoWindowText m_Shown;
    std::vector<int32_t> m_Parameters; // 0x1410F0F30
    bool m_bIsAnswered = false;
    int32_t m_Next = InfoWindowChoice::kEnds;
    bool m_bIsHeld = false;    // the game stands still for it
    uint32_t m_PauseBefore = 0; // +0x5CE54
};
