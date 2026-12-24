#pragma once

#include <cstdint>

/**
 * @brief Saving and "Continue", as whoever asks for them sees them: opens the menu with the save files, holds the game meanwhile, and knows
 * how it went. Class name from RTTI (vtable 0x140B9F638); the object is at 0x141220650.
 */
class CSaveDataMan
{
public:
    static CSaveDataMan& GetInstance(void);

    /** @brief The player may save, at this mail box. 0x1403D61A0 (read). */
    void BeginSave(int32_t SavePoint);

    /** @brief The player gets back what was given up for ending D, in one of the first three files. 0x1403D6210 (read). */
    void BeginSaveAfterD(void);

    /** @brief The player chooses the file to go on with. 0x1403D60C0 (read). */
    void BeginLoad(void);

    /**
     * @brief The settings and what all save files share are written, without asking. 0x1403D6280 (read), with menu number 8:
     * SystemSaveloadMenuRootSequence, which has no picture of its own (0x1404BEB30, read).
     * @param Speaks says "saving" for a moment, and then what came of it
     */
    void BeginSaveSystem(bool Speaks);

    /** @brief One frame, also while the scripts are held. 0x1403D5D50 (read). */
    void Update(float DeltaSeconds);

    /** @brief 0x1403D6090 (read). */
    bool IsBusy(void) const noexcept { return m_Work != Work::None; }

    /** @brief Whether the last one came to an end with a file. 0x1403D60B0 (read). */
    bool HasSucceeded(void) const noexcept { return m_bHasSucceeded; }

private:
    /** @brief +0x10. */
    enum class Work : uint32_t
    {
        None = 0,
        Save = 1,
        Load = 2,
        SaveSystem = 5,
    };

    void UpdateSaveSystem(float DeltaSeconds);
    void Begin(Work Kind, int32_t SavePoint, bool IsAfterEndingD = false);

    Work m_Work = Work::None;
    bool m_bIsClosing = false;
    bool m_bHasSucceeded = false; // +0x18
    float m_SavingSeconds = 0.0f; // how long "saving" still stands there
};
