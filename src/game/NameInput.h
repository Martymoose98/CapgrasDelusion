#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "game/MenuInput.h"
#include "game/TextLanguage.h"

/** @brief The texts of the question for a name, by their numbers in the common text file (read in 0x14047E8A0 and 0x1407086E0). */
enum class NameText : int32_t
{
    Heading = 30100000,
    Empty = 30101000,
    TooLong = 30102000,
    CannotBeUsed = 30103000,
    IsRightButLacksLetters = 30104000,
    IsRight = 30105000,
    Leave = 30106000,
};

/** @brief What the question for a name needs from the outside. Ours: retail's calls its widgets directly. */
class NameInputView
{
public:
    enum class Answer : int32_t
    {
        Pending,
        Yes,
        No, // also for a window that only says something, when it is gone
    };

    virtual ~NameInputView(void) = default;

    /** @brief What is in the field, and how many letters of how many. */
    virtual void ShowName(const std::string& Name, int32_t Letters, int32_t MostLetters) = 0;

    /** @brief A text of the player's language. */
    virtual std::string GetText(NameText Number) const = 0;

    /** @brief Whether the letters of the UI have all of these. */
    virtual bool HasLetters(const std::string& Name) const = 0;

    /** @brief A window in the place of the field, with "yes" and "no" or without. */
    virtual void OpenWindow(const std::string& Text, bool HasChoices) = 0;

    /** @brief The field comes back behind it. 0x140481570 (read). */
    virtual void ShowField(void) = 0;
    virtual Answer GetAnswer(void) const = 0;

    /** @brief The picture goes; IsGone says when nothing of it is left. */
    virtual void Close(void) = 0;
    virtual bool IsGone(void) const = 0;
};

/**
 * @brief The question for the player's name in a new game. Class name from RTTI (vtable 0x140BDC000), as one of the UI's sequences, number
 * 12. Built is what a new game shows: retail also asks here for new names in old save files, after a change of the language, and has a
 * window for what an input method suggests.
 */
class NameInputRootSequence
{
public:
    static constexpr const char* kNameTag = "<INPUT_NAME>"; // 0x14047DE90

    /** @param ForbiddenName the one that was given up for ending D; empty for none (the system save's +0x08). */
    NameInputRootSequence(NameInputView& View, TextLanguage Language, std::string ForbiddenName);

    /** @brief Shows the empty field. */
    void Start(void);

    /**
     * @brief A script wants to know whether the player remembers the name: whatever is typed counts at once, and so does leaving. +0x44,
     * read in 0x14047E8A0.
     */
    void SetAnswerJudged(bool Value) noexcept { m_bIsJudged = Value; }

    /** @brief What was typed since the last frame, in UTF-16; a backspace takes the last letter away. Nothing counts behind a window. */
    void Type(std::u16string_view Letters);

    /** @brief One frame. 0x14047E750 with 0x14047E8A0 (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief The player has decided, either way, and the picture is gone. */
    bool IsDone(void) const { return m_State == State::Ends && m_View.IsGone(); }

    /** @brief The player wants to go back to the title. */
    bool IsCancelled(void) const noexcept { return m_bIsCancelled; }

    /** @brief In UTF-8. */
    const std::string& GetName(void) const noexcept { return m_Name; }

    /** @brief Whether the field takes letters. For tests that write by themselves. */
    bool IsTyping(void) const noexcept { return m_State == State::Types && m_IdleSeconds >= kIdleSeconds; }

private:
    static constexpr float kIdleSeconds = 0.1f; // 0x140D4F044: so long after the last letter a decision counts

    enum class State : uint8_t
    {
        Types,
        AsksName,
        AsksToLeave,
        ReadsMessage,
        Ends,
    };

    void Decide(void);
    void ShowName(void);
    void End(bool IsCancelled);

    NameInputView& m_View;
    std::string m_ForbiddenName;
    int32_t m_MostLetters;
    std::u16string m_Letters;
    std::string m_Name;
    State m_State = State::Types;
    float m_IdleSeconds = 0.0f; // +0x4C
    bool m_bIsCancelled = false;
    bool m_bIsJudged = false;
};
