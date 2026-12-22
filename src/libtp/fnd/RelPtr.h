#pragma once

#include <cstdint>

namespace tp::fnd
{

/**
 * @brief libtp's relative pointer: an s32 counted from its own address, 0 for null. Files are used where they were loaded, with
 * nothing to fix up. Read wherever retail follows one, for example 0x1408ED1F0. The name is ours: it has no type information.
 */
template <typename T>
class RelPtr
{
public:
    RelPtr(void) = default;

    // A copy would sit at another address and so point somewhere else.
    RelPtr(const RelPtr&) = delete;
    RelPtr& operator=(const RelPtr&) = delete;

    const T* Get(void) const noexcept
    {
        if (m_Offset == 0)
        {
            return nullptr;
        }

        return reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(this) + m_Offset);
    }

private:
    int32_t m_Offset;
};

static_assert(sizeof(RelPtr<char>) == sizeof(int32_t));

} // namespace tp::fnd
