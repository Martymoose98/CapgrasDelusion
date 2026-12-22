#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace tp::fs
{

/**
 * @brief libtp's file: a C runtime FILE and a root put in front of every path. Class name, virtual destructor and fields as
 * retail's (RTTI, constructor 0x1407B1ED0, read); its base tp::mem::Allocatable is not built yet. Only reading is here: retail
 * also opens for writing and appending.
 */
class File
{
public:
    File(void) = default;
    virtual ~File(void);

    File(const File&) = delete;
    File& operator=(const File&) = delete;

    /** @brief The root of the paths opened after this; the text must outlive them. 0x1407B2980 (read). */
    void SetRoot(const char* Root) noexcept { m_pRoot = Root; }

    /** @brief Opens root + Path for reading. 0x1407B29C0 (read). Ours refuses a path that is too long; retail cuts it. */
    bool Open(const char* Path) noexcept;

    /** @brief 0x1407B1FD0 (read). */
    void Close(void) noexcept;

    /** @brief The file's size; the position stays. 0x1407B28F0 (read). */
    int64_t GetSize(void) const noexcept;

    /** @brief From the start of the file. 0x1407B2B40 (inferred from its callers). */
    bool Seek(int64_t Offset) noexcept;

    /** @brief Reads up to Size bytes and returns how many there were. 0x1407B2B20 (read). */
    size_t Read(void* Buffer, size_t Size) noexcept;

private:
    FILE* m_pFile = nullptr;
    const char* m_pRoot = "";
};

} // namespace tp::fs
