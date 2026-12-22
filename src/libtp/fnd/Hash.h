#pragma once

#include <cstdint>

namespace tp::fnd
{

/**
 * @brief The 32-bit FNV-1 hash (multiply, then xor) of a NUL-terminated UTF-8 text. info.arc and every PACK store it beside
 * each name. Measured on the shipped names; retail's own function has not been looked for.
 */
uint32_t HashText(const char* Text) noexcept;

/**
 * @brief A name and its hash. The class name is retail's (RTTI); the two fields are read from the constructor of
 * tp::res::ResourcePack (0x1407B8720), which takes one.
 */
class HashTextPtr
{
public:
    HashTextPtr(void) = default;
    explicit HashTextPtr(const char* Text) noexcept : m_Hash(HashText(Text)), m_Text(Text) {}
    HashTextPtr(uint32_t Hash, const char* Text) noexcept : m_Hash(Hash), m_Text(Text) {}

    uint32_t GetHash(void) const noexcept { return m_Hash; }
    const char* GetText(void) const noexcept { return m_Text; }

private:
    uint32_t m_Hash = 0;
    const char* m_Text = nullptr;
};

} // namespace tp::fnd
