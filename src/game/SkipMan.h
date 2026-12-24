#pragma once

#include <cstdint>
#include <functional>
#include <string>

class EventCaptionBoardWidget;
struct SkipInput;

/**
 * @brief How the player skips a scene: anything pressed brings a note that says how, and while it is there Start or Escape skips. The name
 * is from the scripts' _SetSkipManSoundNovelMode; the object is at 0x141207EE0. Films and the credits do it with this, too.
 */
class SkipMan
{
public:
    static SkipMan& GetInstance(void);

    /** @brief The next Update begins again, if there is a scene. 0x1403BFEF0 (read). */
    void Reset(void);

    /** @brief Waits for the player although no scene runs. 0x1403C0280 (read). */
    void Begin(void);

    /**
     * @brief The script acts something out that can be skipped, and this is what it does then, once: 0x14041D0E0, and the end of
     * 0x140415710 (read). The script takes it back when all is over: 0x140418940 (read).
     */
    void BeginForScript(std::function<void(void)> OnSkip);
    void EndForScript(void);

    /** @brief One frame, before the scene has its own. 0x1403BFF40 with 0x1403BFD40 (read). */
    void Update(float DeltaSeconds, const SkipInput& Input);

    /** @brief From the moment the player skips until the next Reset. 0x141207FE8. */
    bool IsWanted(void) const noexcept { return m_bIsWanted; }

    /** @brief _SetAutoEventSkip: whether scenes can be skipped at all; every map begins with yes. 0x1406F6C20 (read). */
    void SetAllowed(bool Value) noexcept { m_bIsAllowed = Value; }

    /** @brief Where the note is shown: null for the board of the captions. Ours, for one that has to lie over a menu. */
    void SetBoard(EventCaptionBoardWidget* pBoard) noexcept { m_pBoard = pBoard; }

    /** @brief _SetDisableAutoEventSkipText: what is said where they cannot. 0x1406F89F0 (read). */
    void SetRefusalText(int32_t Number) noexcept { m_RefusalText = Number; }

private:
    static constexpr float kNoNote = -1.0f;
    static constexpr int32_t kNoText = -1;

    void ShowNote(void);
    void HideNote(void);
    EventCaptionBoardWidget& GetBoard(void) const;

    bool m_bIsActive = false;         // +0x000
    float m_NoteSeconds = kNoNote;    // +0x004, how long the note stays
    bool m_bIsWanted = false;         // +0x108
    bool m_bIsAllowed = true;         // +0x109
    int32_t m_RefusalText = kNoText;  // +0x10C
    std::function<void(void)> m_OnSkip; // in retail +0x191848 of the scripts' object
    int32_t m_NoteText = kNoText;     // what the note says; in retail +0x84 of the board
    EventCaptionBoardWidget* m_pBoard = nullptr;
    bool m_bIsNoteForPad = false;     // +0x80 of the board
};
