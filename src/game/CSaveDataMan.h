#pragma once

#include <cstdint>

/**
 * @brief Saving and "Continue", as whoever asks for them sees them: opens the menu with the save files, holds the game meanwhile, and knows
 * how it went. Class name from RTTI (vtable 0x140B9F638); the object is at 0x141220650. Not built: saving the settings alone (its kinds 5
 * and 6), and the save that gives up its place for ending D.
 */
class CSaveDataMan
{
public:
    static CSaveDataMan& GetInstance(void);

    /** @brief The player may save, at this mail box. 0x1403D61A0 (read). */
    void BeginSave(int32_t SavePoint);

    /** @brief The player chooses the file to go on with. 0x1403D60C0 (read). */
    void BeginLoad(void);

    /** @brief One frame. 0x1403D5D50 (read). */
    void Update(void);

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
    };

    void Begin(Work Kind, int32_t SavePoint);

    Work m_Work = Work::None;
    bool m_bIsClosing = false;
    bool m_bHasSucceeded = false; // +0x18
};
