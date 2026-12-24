#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/ButtonSelectionController.h"
#include "game/GameSaveData.h"
#include "game/MenuInput.h"
#include "game/TextLanguage.h"

/** @brief The game's own messages, by their numbers in the table at 0x140BA0860. CMsgDialog (0x14122B0C8) shows them. */
enum class SystemMessage : uint8_t
{
    Loading = 3,
    MakeNewFile = 4,
    Overwrite = 5,
    Done = 8,
    SaveFailed = 10,
    Saving = 14,
    LoadThis = 20,
    CannotBeLoaded = 32,
    HasOtherFiles = 38,
    ChooseLostFile = 44,
};

/** @brief What the table says about one. */
struct SystemMessageText
{
    uint32_t m_Text;    // of the information windows
    bool m_bIsAnswered; // by a button; else it stays until the next message
};

SystemMessageText GetSystemMessageText(SystemMessage Message) noexcept;

/** @brief When a file was saved, in the order of the language. In 0x1404BD020 (read), with the tables at 0x140BF1C90 and 0x1412F03F0. */
std::string MakeDateText(const GameSaveDate& Date, TextLanguage Language);

/** @brief "12:34:56", but never more than 99:59:59. In 0x1404BD020 (read). */
std::string MakePlayTimeText(double Seconds);

/** @brief The menu's sounds, by their numbers in the sound table (read at their callers). */
enum class SaveMenuSound : uint32_t
{
    Decide = 5, // the same as for the cursor
    Refused = 8,
    Open = 13,
    Close = 14,
};

/** @brief What the menu of the save files needs from the outside. Ours: retail's calls its widgets and the save's manager directly. */
class SaveMenuView
{
public:
    virtual ~SaveMenuView(void) = default;

    /** @brief A save file, or null for an empty place. */
    virtual const GameSaveData* GetFile(int32_t Slot) const = 0;
    virtual bool IsFileValid(int32_t Slot) const = 0;

    /** @brief The game as it is becomes this file. */
    virtual bool Save(int32_t Slot) = 0;

    /** @brief The game becomes what this file has. */
    virtual void Load(int32_t Slot) = 0;

    /** @brief Fills one of the three rows; null for an empty place. */
    virtual void ShowRow(int32_t Row, const GameSaveData* pFile) = 0;
    virtual void SetRowLook(int32_t Row, bool IsChosen, bool IsUsable) = 0;

    /** @brief The row under a point (0 to 1 over the picture), or -1. */
    virtual int32_t FindRowAt(float X, float Y) const = 0;

    virtual void OpenMessage(SystemMessage Message) = 0;
    virtual bool IsMessageOpen(void) const = 0;

    /** @brief The answer to the last message, once it is closed. */
    virtual bool HasSaidYes(void) const = 0;

    virtual void PlaySe(SaveMenuSound Sound) = 0;

    /** @brief The picture goes; IsGone says when nothing of it is left. */
    virtual void Close(void) = 0;
    virtual bool IsGone(void) const = 0;
};

/**
 * @brief The menu with the save files, for saving at a mail box and for "Continue". Class name from RTTI (vtable 0x140BF0DB0), as one of
 * the UI's sequences, number 7. Not built: the file that gives up its place for ending D, which must be saved once (+0x9A and +0x9B).
 */
class SaveloadMenuRootSequence
{
public:
    static constexpr int32_t kRowCount = 3;
    static constexpr int32_t kNoSlot = -1;

    enum class Mode : uint32_t
    {
        Save = 0,
        Load = 1,
    };

    /** @brief Which files it shows. */
    struct Files
    {
        int32_t m_FirstSlot = 0;         // or 3 for the other three, on the way to ending E (+0x99)
        bool m_bAreNewToPlayer = false;  // a message says that there are others now
        bool m_bIsAfterEndingD = false;  // the player gets back what was given up, and is asked where (+0x9B)
    };

    SaveloadMenuRootSequence(SaveMenuView& View, Mode Purpose, const Files& Shown) noexcept
        : m_View(View), m_Mode(Purpose), m_Files(Shown)
    {
    }

    /** @brief 0x1404B9320 (read). */
    void Start(void);

    /** @brief One frame. 0x1404BA000 with 0x1404BA850 for saving and 0x1404BA2C0 for loading (read). */
    void Update(const MenuInput& Input, float DeltaSeconds);

    /** @brief The player has left it, and its picture is gone. */
    bool IsDone(void) const noexcept { return m_State == State::Done; }

    /** @brief The file that was saved last, or the one that was loaded; kNoSlot if there is none. */
    int32_t GetSlot(void) const noexcept { return m_DoneSlot; }

    /** @brief Whether a button would count for the menu itself. For tests. */
    bool IsChoosing(void) const noexcept { return m_State == State::Chooses && !m_View.IsMessageOpen(); }
    int32_t GetSelection(void) const noexcept { return m_Selection.GetSelection(); }

private:
    /** @brief +0x40. Retail counts both ways in one list, with these numbers. */
    enum class State : uint32_t
    {
        Chooses = 0,
        Asks = 1,
        Saves = 2,
        IsSaving = 3,
        Loads = 4,
        IsLoading = 5,
        HasLoaded = 6,
        Closes = 8,
        Done = 10,
    };

    int32_t GetChosenSlot(void) const noexcept { return m_Files.m_FirstSlot + m_Selection.GetSelection(); }
    bool IsUsable(int32_t Row) const { return m_Mode == Mode::Save || m_View.GetFile(m_Files.m_FirstSlot + Row) != nullptr; }

    void Choose(const MenuInput& Input, float DeltaSeconds);
    void Decide(void);
    void ShowSelection(void);
    void Close(void);

    SaveMenuView& m_View;
    Mode m_Mode;                          // +0x90
    Files m_Files;
    ButtonSelectionController m_Selection; // +0x48
    State m_State = State::Done;
    float m_WaitSeconds = 0.0f;           // +0xAC
    int32_t m_DoneSlot = kNoSlot;
};
