#pragma once

#include <cstdint>
#include <vector>

/** @brief Refers to a T of a CHandleMan that may be gone. Class name from the code's texts; both numbers 0 is no object. */
template <typename T>
struct CHandle
{
    uint32_t m_Index = 0;
    uint32_t m_Serial = 0;

    bool operator==(const CHandle&) const = default;
};

/**
 * @brief Cavia's handles: every CActor has one from its constructor (0x1401189D0) to its destructor (0x1400EDAA0) (read). Class name and
 * capacity are retail's (RTTI: CHandleMan<CActor, 4096>, a cgl::Singleton; the effects have one of their own).
 */
template <typename T, uint32_t kCapacity>
class CHandleMan
{
public:
    /** @brief 0x1400B1550 (read). */
    CHandleMan(void) : m_Items(kCapacity, nullptr), m_Serials(kCapacity, kFreeSerial)
    {
        m_Free.reserve(kCapacity);

        for (uint32_t Index = 0; Index < kCapacity; ++Index)
        {
            m_Free.push_back(Index);
        }
    }

    CHandleMan(const CHandleMan&) = delete;
    CHandleMan& operator=(const CHandleMan&) = delete;

    /** @brief The empty handle when the table is full. The place that was freed last is given out first. */
    CHandle<T> Allocate(T& Object)
    {
        if (m_Free.empty())
        {
            return {};
        }

        const uint32_t Index = m_Free.back();
        m_Free.pop_back();
        m_Items[Index] = &Object;
        m_Serials[Index] = m_NextSerial;

        const CHandle<T> Result = { Index, m_NextSerial };
        m_NextSerial = m_NextSerial == UINT32_MAX ? kFirstSerial : m_NextSerial + 1;

        return Result;
    }

    /** @brief Does nothing for a handle whose object is gone already. */
    void Release(CHandle<T>& Handle)
    {
        if (Find(Handle) != nullptr)
        {
            m_Items[Handle.m_Index] = nullptr;
            m_Serials[Handle.m_Index] = kFreeSerial;
            m_Free.push_back(Handle.m_Index);
        }

        Handle.m_Serial = 0;
    }

    /** @brief 0x1400B1960 (read). The check of the index is ours. */
    T* Find(const CHandle<T>& Handle) const noexcept
    {
        const bool IsCurrent = Handle.m_Serial != 0 && Handle.m_Index < kCapacity && m_Serials[Handle.m_Index] == Handle.m_Serial;

        return IsCurrent ? m_Items[Handle.m_Index] : nullptr;
    }

private:
    static constexpr uint32_t kFreeSerial = 1;
    static constexpr uint32_t kFirstSerial = 2;

    uint32_t m_NextSerial = kFirstSerial; // +0x08
    std::vector<T*> m_Items;              // +0x10
    std::vector<uint32_t> m_Serials;      // +0x8010
    std::vector<uint32_t> m_Free;         // +0xC010, a linked list there
};
