#pragma once

#include <bit>
#include <cstdint>

namespace tp::fnd
{

/**
 * @brief Refers to a T that may be gone: a number that finds the object, or nothing once it was deleted. Class name, the capacity as a
 * parameter and the Node in the object's bases are retail's (RTTI: SafeHandle<tp::fwk::Actor, 5120>, 4096 for effects). The low bits are
 * the place in a table, the others a serial number. Read in the constructor and destructor of tp::fwk::Actor (0x14003F1E0, 0x14003F010).
 */
template <typename T, uint32_t kCapacity>
class SafeHandle
{
public:
    static constexpr uint32_t kIndexBits = std::bit_width(kCapacity); // 13 for both capacities that were read
    static constexpr uint32_t kIndexMask = (1u << kIndexBits) - 1;
    static constexpr uint32_t kNoSerial = UINT32_MAX >> kIndexBits; // also how many serial numbers there are

    /** @brief The part of a T that enters it into the table for as long as it lives. */
    class Node
    {
    public:
        explicit Node(T& Object) noexcept : m_Value(Enter(Object)) {}

        ~Node(void)
        {
            Slot& Own = s_Slots[m_Value & kIndexMask];

            // Ours: retail does not ask, so an object that found the table full empties the first slot when it goes.
            if (Own.m_Serial == m_Value >> kIndexBits)
            {
                Own = {};
            }
        }

        Node(const Node&) = delete;
        Node& operator=(const Node&) = delete;

        SafeHandle GetHandle(void) const noexcept { return SafeHandle(m_Value); }

    private:
        uint32_t m_Value; // +0xC0 of an actor
    };

    SafeHandle(void) = default;

    /** @brief The object, or null when it is gone or the handle is empty. */
    T* Get(void) const noexcept
    {
        const uint32_t Serial = m_Value >> kIndexBits;
        const Slot& Found = s_Slots[m_Value & kIndexMask];

        return Serial != kNoSerial && Found.m_Serial == Serial ? Found.m_pObject : nullptr;
    }

    explicit operator bool(void) const noexcept { return Get() != nullptr; }
    bool operator==(const SafeHandle&) const = default;

private:
    struct Slot
    {
        T* m_pObject = nullptr;
        uint32_t m_Serial = kNoSerial;
    };

    explicit SafeHandle(uint32_t Value) noexcept : m_Value(Value) {}

    /**
     * @brief The next free slot behind the last one that was given out, so a slot rests as long as possible. An object that finds the
     * table full lives on without a slot, and its handle finds nothing.
     */
    static uint32_t Enter(T& Object) noexcept
    {
        s_LastSerial = (s_LastSerial + 1) % kNoSerial;

        for (uint32_t Step = 0; Step < kCapacity; ++Step)
        {
            const uint32_t Index = (s_NextIndex + Step) % kCapacity;

            if (s_Slots[Index].m_pObject == nullptr)
            {
                s_Slots[Index] = { &Object, s_LastSerial };
                s_NextIndex = (Index + 1) % kCapacity;

                return s_LastSerial << kIndexBits | Index;
            }
        }

        return s_LastSerial << kIndexBits;
    }

    // One table for each kind of handle, used on the game's thread only, as in retail.
    static inline Slot s_Slots[kIndexMask + 1]; // 0x141538F70 for actors
    static inline uint32_t s_NextIndex = 0;     // 0x145229E90
    static inline uint32_t s_LastSerial = 0;    // 0x145229E94

    uint32_t m_Value = UINT32_MAX;
};

} // namespace tp::fnd
