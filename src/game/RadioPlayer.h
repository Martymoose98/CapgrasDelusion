#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "game/CAudioMan.h"
#include "game/RadioTexts.h"

/** @brief What the radio needs from the outside. Ours: retail's calls its widget, the voices and the scripts directly. */
class RadioView
{
public:
    virtual ~RadioView(void) = default;

    virtual void OpenWindow(int32_t Talker) = 0;

    /** @param IsAtOnce without the picture of closing */
    virtual void CloseWindow(bool IsAtOnce) = 0;

    /** @brief Whether anything of the window is still there. */
    virtual bool IsWindowOpen(void) const = 0;

    /** @brief Open, and neither coming nor going. */
    virtual bool IsWindowReady(void) const = 0;

    /** @brief The text and who says it. An empty text hides the window without closing it. */
    virtual void ShowText(int32_t Talker, const std::string& Text) = 0;

    /** @brief The lines of a text: the window has room for one. Its tags are gone already. */
    virtual std::vector<std::string> BreakText(const std::string& Text) const = 0;
    virtual void RunCalls(const std::string& Calls) = 0;

    virtual SoundHandle PlayVoice(const std::string& Line) = 0;
    virtual void StopVoice(SoundHandle Voice) = 0;
    virtual bool IsVoicePlaying(SoundHandle Voice) const = 0;

    /** @brief In seconds; 0 as long as it is not known. */
    virtual float GetVoiceDuration(SoundHandle Voice) const = 0;
};

/**
 * @brief What is said while the game goes on: one sentence after the other, each as long as its voice or for a time, and what waits its
 * turn. The part at +0x100 of retail's radio window (0x144B872F0); its functions lie from 0x1400C8360 to 0x1400CBCE0. It has no class name.
 */
class RadioPlayer
{
public:
    RadioPlayer(RadioView& View, const RadioTexts& Texts) noexcept : m_View(View), m_Texts(Texts) {}

    /**
     * @brief Asks for a number. What is less important than the radio that is on is dropped, what is not waits until its sentence is over,
     * and the most important kind cuts the others off, but waits for one of its own. What is dropped still calls the script.
     * 0x1404AADE0 and 0x1400C9410 (read).
     */
    void Ask(int32_t Number);

    /** @brief One frame. 0x1404AAB90 (read). */
    void Update(float DeltaSeconds);

    /** @brief Ends what is on, as if it had been said. What waits comes a little later. 0x1404AB180 (read). */
    void Close(bool IsAtOnce);

    /** @brief Ends what is on and all that waits. 0x1400CA540 (read). */
    void CloseAll(void);

    /** @brief The same behind the sentence that is on. 0x1400CA470 (read). @param IsAll without what waits */
    void CloseAfterSentence(bool IsAll);

    /** @brief Forgets everything without a word to the scripts, before the texts go. */
    void Reset(void);

    /**
     * @brief How long the lines of a long sentence stay. In Japanese and English for their share of the voice, and the last one for the
     * sentence's own seconds more; in the other languages for their share alone, but at least a second. 0x1400C97D0 and 0x1400CAAE0 (read).
     */
    void SetTranslated(bool IsTranslated) noexcept { m_bIsTranslated = IsTranslated; }

    /** @brief How much of the text's letters is there: all come together, and evenly. 0x1400CB760 (read). */
    float GetTextOpacity(void) const noexcept { return m_TextSeconds < kTextSeconds ? m_TextSeconds / kTextSeconds : 1.0f; }

    /** @brief From the first Ask until the window is gone. 0x1404AAD50 (read). */
    bool IsOpen(void) const noexcept { return m_bIsOpen; }

private:
    /** @brief The numbers are retail's: the table of their functions is at 0x1410EE2A8. */
    enum class State : int32_t
    {
        Idle = 0,
        Begins = 1,
        VoiceAwaited = 2,
        TextComes = 3,
        ByTime = 4,
        ByVoice = 5,
    };

    static constexpr float kTextSeconds = 0.3f; // until all letters are there

    /** @brief A part of a sentence that is too long for the window. */
    struct Page
    {
        std::string m_Text;
        float m_Seconds = 0.0f;
    };

    bool MayStart(const RadioRecord& Record);
    bool Start(int32_t Number);
    bool StartSentence(size_t Index);
    void SharePageSeconds(void);

    void UpdateVoiceAwaited(float DeltaSeconds);
    void UpdateTextComes(float DeltaSeconds);
    void UpdateByTime(float DeltaSeconds);
    void UpdateByVoice(float DeltaSeconds);

    float GetSentenceSeconds(void) const;
    void EndPage(void);
    void EndSentence(void);
    void EndRecord(void);

    /** @brief Lets go of what is on, and runs the calls of all its sentences that were not there yet. 0x1400C9670 (read). */
    void Drop(bool RunsEndCalls);
    void RunAllCalls(const RadioRecord* pRecord, size_t FirstSentence);
    void DropWaitingOne(void);
    void DropAllWaiting(void);
    int32_t TakeWaiting(void);
    void StartWaiting(void);
    void CloseAsAsked(void);

    const RadioSentence& GetSentence(void) const { return m_pRecord->m_Sentences[m_Sentence]; }
    bool IsVoicePlaying(void) const { return m_Voice && m_View.IsVoicePlaying(m_Voice); }

    RadioView& m_View;
    const RadioTexts& m_Texts;
    State m_State = State::Idle;
    const RadioRecord* m_pRecord = nullptr;  // +0xBCC50
    size_t m_Sentence = 0;                   // +0xBCC58
    int32_t m_Next = RadioRecord::kNone;     // +0xBCC5C: comes when the window has closed
    float m_Seconds = 0.0f;                  // +0xBCC60
    float m_VoiceSeconds = 0.0f;             // +0xBCC64: how long the voice has been awaited
    float m_TextSeconds = 0.0f;              // +0x8C0C of the text at +0x10
    SoundHandle m_Voice;
    bool m_bHasVoice = false;                // +0xBCC68
    std::vector<Page> m_Pages;               // +0xBD1F0; empty when the sentence has one line
    size_t m_Page = 0;
    std::deque<int32_t> m_Queue;             // +0xCD22C: the most important ones, up to eight
    int32_t m_Waiting = RadioRecord::kNone;  // +0xCD274: one of the others
    std::optional<bool> m_ClosesAfterSentence; // +0xCD278: whether with all that waits
    bool m_bIsOpen = false;                  // +0xCD5C0 of the window
    int32_t m_IdleFrames = 0;                // 0x144C548B8
    size_t m_LetterCount = 0;                // +0xBD200
    bool m_bIsTranslated = false;
};
