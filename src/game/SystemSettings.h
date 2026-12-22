#pragma once

#include <functional>
#include <utility>

#include "game/GameSaveDataManager.h"
#include "game/TextLanguage.h"

/**
 * @brief Hands the player's settings to whoever goes by them: after the start, and when the options' menu has changed them. The work of
 * 0x1403B3E30 and of 0x140495180 (read); the name is ours, and in retail most of the game asks the save's copy itself.
 */
class SystemSettings
{
public:
    static SystemSettings& GetInstance(void);

    /** @brief Who hands a new language of the texts to all that show some. */
    void SetLanguageListener(std::function<void(TextLanguage)> Listener) { m_LanguageListener = std::move(Listener); }

    /** @brief All but the language of the texts and the difficulty, which the title chooses for a new game. */
    void Apply(const SystemSaveData& Settings);

    /** @brief The four volumes alone: one hears them while the bar moves. */
    void ApplyVolumes(const SystemSaveData& Settings);

    void ApplyTextLanguage(const SystemSaveData& Settings);
    void ApplyDifficulty(const SystemSaveData& Settings);

    /**
     * @brief Once a frame: while another window is in front the game is silent, unless the player wants to hear it. 0x140068E50 and
     * 0x140068D80 (read). Retail does it when the window's message comes; ours in the next frame, on the thread that owns the sound.
     */
    void FollowWindow(bool IsActive);

    /** @brief Whether the game goes on while another window is in front; if not, the home menu opens. 0x1411FE00C in retail. */
    bool PlaysWithoutFocus(void) const noexcept { return m_bPlaysWithoutFocus; }

    /** @brief Whether the captions of scenes are to be seen. 0x1411FDFFC in retail. */
    bool HasSubtitles(void) const noexcept { return m_bHasSubtitles; }

    /** @brief Whether the player bleeds. The blood of enemies does not ask. 0x1411FDFE4 in retail. */
    bool HasBlood(void) const noexcept { return m_bHasBlood; }

    /** @brief What lies over the map; one switch turns all of it off. */
    bool ShowsPlayerGauges(void) const noexcept { return m_bShowsPlayerGauges; }
    bool ShowsBossGauge(void) const noexcept { return m_bShowsBossGauge; }
    bool ShowsSmallMap(void) const noexcept { return m_bShowsSmallMap; }

private:
    SystemSettings(void) = default;

    void ApplyInput(const SystemSaveData& Settings);
    void ApplyCamera(const SystemSaveData& Settings);
    void ApplyPicture(const SystemSaveData& Settings);

    std::function<void(TextLanguage)> m_LanguageListener;
    bool m_bHasSubtitles = true;
    bool m_bHasBlood = true;
    bool m_bPlaysWithoutFocus = false;
    bool m_bSoundsWithoutFocus = false; // 0x1411FE0A0
    bool m_bIsSilent = false;
    bool m_bShowsPlayerGauges = true;
    bool m_bShowsBossGauge = true;
    bool m_bShowsSmallMap = true;
};
