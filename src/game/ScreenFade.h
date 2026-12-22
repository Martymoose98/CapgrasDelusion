#pragma once

#include <cstdint>

/**
 * @brief The colour that lies over the whole picture while a map comes or goes. Retail has four of these, 0x180 bytes each from 0x144B1C560
 * on; the scripts work with the third, at 0x144B1C860. It has no type information; the name is ours.
 */
class ScreenFade
{
public:
    /** @brief The numbers are retail's: with the first the picture is black, with the other two white. */
    enum class Colour : int32_t
    {
        None = 0,
        Black = 1,
        White = 2,
        OtherWhite = 5,
    };

    /** @brief Where among the pictures of the user interface it lies; a higher number is drawn later. */
    static constexpr int32_t kBelowWindows = 0x1A;
    static constexpr int32_t kBetween = 0x1C;
    static constexpr int32_t kAboveAll = 0x20;

    void SetPriority(int32_t Priority) noexcept { m_Priority = Priority; }

    /**
     * @brief Whether it covers talks and captions. The numbers are read in the commands of the scripts (0x1406E9160); that the windows lie
     * between them is inferred: scripts let people talk 49 times, and show 58 captions, after the picture has gone with the lowest one.
     */
    bool CoversWindows(void) const noexcept { return m_Priority >= kAboveAll; }

    /** @brief The one of the scripts. */
    static ScreenFade& GetInstance(void);

    /** @brief The one of the scenes, the second, at 0x144B1C6E0. */
    static ScreenFade& GetSceneInstance(void);

    /** @brief The picture comes out. From another colour it starts covered. 0x14042B140 (read). */
    void ShowPicture(Colour Which, float Seconds) noexcept;

    /** @brief The picture goes away. From another colour it starts uncovered. 0x14042B280 (read). */
    void HidePicture(Colour Which, float Seconds) noexcept;

    /** @brief The picture comes out later, from the same colour. 0x14042B4D0 (read). @param Delay seconds until it begins to */
    void ShowPictureLater(float Seconds, float Delay) noexcept;

    /** @brief 0x14042AEB0 (read). */
    void Update(float DeltaSeconds) noexcept;

    /** @brief Whether nothing changes any more; retail lets a moment pass before the picture comes, and after it has gone. */
    bool IsDone(void) const noexcept { return !m_bIsMoving && m_bHasSettled; }

    bool HasSettled(void) const noexcept { return m_bHasSettled; }

    /** @brief How much is covered, 0 to 1. */
    float GetCover(void) const noexcept { return m_Cover / kCovered; }
    Colour GetColour(void) const noexcept { return m_Colour; }

    /** @brief The same as it will be, and whether it is on its way there. */
    float GetCoverToCome(void) const noexcept { return m_Goal / kCovered; }
    bool IsMoving(void) const noexcept { return m_bIsMoving; }
    bool IsWhite(void) const noexcept { return m_Colour == Colour::White || m_Colour == Colour::OtherWhite; }

private:
    int32_t m_Priority = kAboveAll;
    static constexpr float kCovered = 255.0f;
    static constexpr float kPauseSeconds = 0.2f; // 0x140ABEBE4

    bool m_bMayStart = true;           // +0x131
    bool m_bHasSettled = true;         // +0x132
    float m_PausedSeconds = 0.0f;      // +0x134
    bool m_bIsMoving = false;          // +0x144
    float m_Cover = 0.0f;              // +0x148
    float m_Goal = 0.0f;               // +0x14C
    float m_SecondsLeft = 0.0f;        // +0x150
    Colour m_Colour = Colour::None;    // +0x154
    bool m_bShowsLater = false;        // +0x168
    float m_LaterDelay = 0.0f;         // +0x16C
    float m_LaterSeconds = 0.0f;       // +0x174
};
