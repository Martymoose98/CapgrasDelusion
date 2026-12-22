#pragma once

#include <cstdint>

#include "game/ButtonSelectionController.h"
#include "game/MenuInput.h"

/** @brief The menu's sounds, by their numbers in the sound table (read in 0x140453660). */
enum class GameOverSound : uint32_t
{
    Decide = 1,
    Cursor = 5,
};

/** @brief What the menu after the player's death needs from the outside. Ours: retail's calls its widgets directly. */
class GameOverView
{
public:
    virtual ~GameOverView(void) = default;

    virtual void SetChosen(int32_t Button, bool IsChosen) = 0;

    /** @brief The button that was taken says so. */
    virtual void PlayEnter(int32_t Button) = 0;

    /** @brief The button under a point (0 to 1 over the picture), or -1. */
    virtual int32_t FindButtonAt(float X, float Y) const = 0;

    /** @brief Whether the player really wants to leave. */
    virtual void OpenQuestion(void) = 0;
    virtual bool IsQuestionOpen(void) const = 0;

    /** @brief The answer to the question, once it is closed. */
    virtual bool HasSaidYes(void) const = 0;

    virtual void PlaySe(GameOverSound Sound) = 0;

    /** @brief The picture goes; IsGone says when nothing of it is left. */
    virtual void Close(void) = 0;
    virtual bool IsGone(void) const = 0;
};

/**
 * @brief The menu after the player's death: go on, or back to the title. Class name from RTTI (vtable 0x140BC77B8), as one of the UI's
 * sequences, number 14.
 */
class GameOverRootSequence
{
public:
    static constexpr int32_t kButtonCount = 2;

    /** @brief What the player has chosen: +0x24 of its context, which 0x140708120 waits for. */
    enum class Result : uint32_t
    {
        None = 0,
        Again = 1,
        Title = 2,
    };

    explicit GameOverRootSequence(GameOverView& View) noexcept : m_View(View) {}

    /** @brief 0x140452FF0 (read). */
    void Start(void);

    /** @brief One frame. 0x1404534E0 (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief None until its picture is gone. */
    Result GetResult(void) const noexcept { return m_Result; }

    /** @brief Whether a button would count for the menu itself. For tests. */
    bool IsChoosing(void) const noexcept { return m_State == State::Chooses; }

private:
    /** @brief +0x88, with retail's numbers. */
    enum class State : uint32_t
    {
        Chooses = 0,
        Asks = 1,
        Enters = 2,
        Closes = 3,
        Done = 5,
    };

    void Choose(const MenuInput& Input, float DeltaSeconds);
    void Enter(void);

    GameOverView& m_View;
    ButtonSelectionController m_Selection; // +0x48
    State m_State = State::Done;
    float m_EnterSeconds = 0.0f;           // +0x8C
    Result m_Result = Result::None;
};
