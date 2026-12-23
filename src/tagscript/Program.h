#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace tagscript
{

/**
 * @brief A program of an animal, a boss or a bullet, as it lies in its file. Ours looks into the bytes of the file, as retail does. The
 * type information does not name it, so the name is ours.
 */
class Program
{
public:
    static constexpr int32_t kNotFound = -1;

    /**
     * @brief Looks for a program by its name in a file, which may have several. Not valid if it is not there or damaged. The bytes have to
     * outlive it. 0x140116C80 and 0x14010F340 (read).
     */
    static Program Find(std::span<const uint8_t> File, std::string_view Name);

    /** @brief How many programs a file has, and the name of one. */
    static size_t GetCount(std::span<const uint8_t> File) noexcept;
    static std::string_view GetName(std::span<const uint8_t> File, size_t Index) noexcept;

    bool IsValid(void) const noexcept { return !m_Code.empty(); }
    std::span<const uint8_t> GetCode(void) const noexcept { return m_Code; }

    /** @brief The number of a function, or kNotFound. 0x140115B70 (read), which looks from the middle on if there are many. */
    int32_t FindFunction(std::string_view Name) const noexcept;

    /** @brief The name of one, for the log; empty for one that there is not. */
    std::string_view GetFunctionName(int32_t Function) const noexcept;

    size_t GetFunctionCount(void) const noexcept { return m_Functions.size() / kFunctionSize; }

    /** @brief How many values a function asks for; 0 for one that there is not. */
    size_t GetArgumentCount(int32_t Function) const noexcept;

    /** @brief Where a function begins in the code. The first is what runs once when the program is opened. */
    std::optional<uint32_t> GetFunctionStart(int32_t Function) const noexcept;

    /** @brief How many values it keeps from one call to the next. */
    size_t GetGlobalCount(void) const noexcept { return m_Globals.size() / kGlobalSize; }

    /** @brief A text by its place in the file, as the code names it. Empty if there is none. */
    std::string_view GetText(uint32_t Offset) const noexcept;

private:
    static constexpr size_t kFunctionSize = 20;
    static constexpr size_t kGlobalSize = 8;

    std::span<const uint8_t> m_Code;      // sone
    std::span<const uint8_t> m_Functions; // smtb
    std::span<const uint8_t> m_Globals;   // dict
    std::span<const uint8_t> m_Texts;     // strd, of all programs of the file
};

} // namespace tagscript
