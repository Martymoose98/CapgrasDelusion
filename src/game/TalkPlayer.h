#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/ButtonSelectionController.h"
#include "game/CAudioMan.h"
#include "game/MenuInput.h"
#include "game/TalkPages.h"
#include "game/TalkTexts.h"

/** @brief The sizes of the window. The numbers are retail's, 0x1404EB5E0 (read); the names are ours, and many are the same composition. */
enum class TalkWindowKind : int32_t
{
    Small = 1,
    Middle = 2,
    MiddleHigh = 3,
    Large = 4,
    Choices3 = 5, // to 10: for so many choices, and a question
    Choices4 = 6,
    Choices5 = 7,
    Choices6 = 8,
    Choices7 = 9,
    Choices8 = 10,
    Full = 11, // over the whole picture: black, white, with a picture behind it
    FullWhite = 12,
    FullPicture = 13,
    ShortChoices2 = 14, // to 19
    ShortChoices3 = 15,
    ShortChoices4 = 16,
    ShortChoices5 = 17,
    ShortChoices6 = 18,
    ShortChoices7 = 19,
};

/** @brief How many lines a window has. The table at 0x140C016D8 (measured). */
size_t GetTalkLineCount(TalkWindowKind Kind) noexcept;

/** @brief The talk's sounds, by their numbers in the sound table. */
enum class TalkSound : uint32_t
{
    Decide = 2, // inferred: as in the information windows
    Next = 5,   // 0x1404E0E10 and 0x1404E10F0 (read); also when the mark moves (inferred)
};

/** @brief What a talk needs from the outside. Ours: retail's calls its widgets, the voices and the actors directly. */
class TalkView
{
public:
    virtual ~TalkView(void) = default;

    /** @param HasQuestion whether there is a text above the choices */
    virtual void OpenWindow(TalkWindowKind Kind, bool HasQuestion) = 0;
    virtual void CloseWindow(bool IsAtOnce) = 0;

    /** @brief Whether its picture of opening is over; and whether anything of it is still there. */
    virtual bool IsWindowReady(void) const = 0;
    virtual bool IsWindowOpen(void) const = 0;

    virtual void ShowTalker(int32_t Talker) = 0;
    virtual void ShowText(const std::string& Text) = 0;
    virtual std::vector<std::string> BreakText(const std::string& Text) const = 0;

    /** @brief The sign that a button is awaited. */
    virtual void SetWaitIcon(bool IsShown) = 0;

    /** @brief An empty list takes them away. */
    virtual void ShowChoices(const std::vector<TalkChoice>& Choices) = 0;
    virtual void SetMarked(int32_t Choice) = 0;

    /** @brief The choice under a point (0 to 1 over the picture), or -1. */
    virtual int32_t FindChoiceAt(float X, float Y) const = 0;
    virtual void PlaySe(TalkSound Sound) = 0;

    /** @param Speaker the number of the actor, which the function gets first */
    virtual void RunCalls(const std::string& Calls, int32_t Speaker) = 0;

    virtual SoundHandle PlayVoice(const std::string& Line) = 0;
    virtual void StopVoice(SoundHandle Voice) = 0;
    virtual bool IsVoicePlaying(SoundHandle Voice) const = 0;

    /** @brief One of a list that a script has made was chosen. */
    virtual void AnswerScript(int32_t Place) = 0;

    /** @brief All whom a talk names get ready for it; null when it is over for them. */
    virtual void ShowTalkers(const TalkRecord* pRecord) = 0;

    /** @brief The voice of the sentence is over, or it had none. */
    virtual void OnVoiceEnd(void) = 0;

    /** @brief Those who talk turn and move their mouths and hands. Null when nobody says anything any more. */
    virtual void ShowSpeaking(const TalkSentence* pSentence) = 0;

    /** @brief The game waits, or goes on. */
    virtual void HoldGame(bool IsHeld) = 0;
};

/**
 * @brief A talk: sentence after sentence, page after page, with what the player answers. Retail's CTalkWindow (0x144C56970) with the text
 * part in it at +0x108; its functions lie from 0x1404DE3C0 to 0x1404E5F30.
 */
class TalkPlayer
{
public:
    TalkPlayer(TalkView& View, const TalkTexts& Texts) noexcept : m_View(View), m_Texts(Texts) {}

    /** @brief For the talks from now on. 0x1404E0910 (read): 0 changes nothing, and what is no kind is the small one. */
    void SetWindowKind(int32_t Kind) noexcept;
    TalkWindowKind GetWindowKind(void) const noexcept { return m_Kind; }

    /** @brief 0x1404DFF00 (read). @return false when there is no such talk or it has nothing to say. */
    bool Start(int32_t Number);

    /** @brief One frame. 0x1404E0880, 0x1404DE3F0 and 0x1404E2AB0 (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief Ends it, as if the last sentence had been said. 0x1404E0A50 (read). */
    void Close(bool IsAtOnce);

    /** @brief Until the window is gone. 0x1404DFAE0 (read at its callers). */
    bool IsOpen(void) const noexcept { return m_Window != Window::Closed; }

    /** @brief Forgets everything without a word to the scripts, before the texts go. */
    void Reset(void);

private:
    /** @brief The table of their functions is at 0x1412F38A0. */
    enum class Window : int32_t
    {
        Closed = 0,
        Opening = 1,
        Open = 2,
        Closing = 3,
    };

    /** @brief The table of their functions is at 0x1412F38C0. Three more are for the choices of other tags than <LIST>. */
    enum class State : int32_t
    {
        Over = 0,
        Begins = 1,
        VoiceAwaited = 2,
        TextComes = 3,
        PageRead = 4,
        Stopped = 5,
        ChoicesCome = 6,
        Choosing = 7,
    };

    bool StartRecord(int32_t Number);
    bool StartSentence(size_t Index);
    void StartPage(size_t Index);
    void ShowPiece(void);

    void UpdateText(const MenuInput& Input, float DeltaSeconds);
    void UpdateTextComes(const MenuInput& Input, float DeltaSeconds);
    void UpdatePageRead(const MenuInput& Input);
    void UpdateStopped(const MenuInput& Input);
    void UpdateChoicesCome(const MenuInput& Input);
    void UpdateChoosing(const MenuInput& Input, float DeltaSeconds);
    void Choose(int32_t Choice);

    /** @brief The calls behind a sentence: at once if more is said, else when the window goes. 0x1404E17D0 (read). */
    void RunEndCalls(bool GoesOn);
    void RunLastCalls(void);
    void EndSentence(void);
    void EndText(void);
    void StopVoice(void);
    void EndWindow(void);

    size_t FindSentence(size_t Index) const noexcept;
    bool HasNext(void) const noexcept;
    const TalkSentence& GetSentence(void) const { return m_pRecord->m_Sentences[m_Sentence]; }
    const TalkPiece& GetPiece(void) const { return m_Pages[m_Page].m_Pieces[m_Piece]; }

    TalkView& m_View;
    const TalkTexts& m_Texts;
    TalkWindowKind m_Kind = TalkWindowKind::Small; // +0x4A4168
    Window m_Window = Window::Closed;              // +0x0
    State m_State = State::Over;                   // +0x108
    const TalkRecord* m_pRecord = nullptr;         // +0x462F38 of the text part, as all that follow
    size_t m_Sentence = 0;                         // +0x462F40
    std::vector<TalkPage> m_Pages;
    size_t m_Page = 0;
    size_t m_Piece = 0;
    std::string m_TextBefore;      // what stays above, in a talk of the kind Added
    float m_Seconds = 0.0f;
    SoundHandle m_Voice;
    bool m_bAwaitsVoiceEnd = false; // +0x46309B, the other way round
    ButtonSelectionController m_Selection;
    int32_t m_Marked = kNoChoice;
    std::string m_LastCalls;       // +0x463078
    int32_t m_LastSpeaker = 0;     // +0x463074

    static constexpr int32_t kNoChoice = -1;
};
