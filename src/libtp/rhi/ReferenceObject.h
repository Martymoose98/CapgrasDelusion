#pragma once

#include <atomic>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "libtp/fnd/Text.h"

namespace tp::rhi
{

/**
 * @brief The base of every rhi object: starts with one reference and deletes itself with the last. Class name from RTTI, the count
 * at +0x08 read. Retail defers the deletion to a garbage collector (thread "rhi garbage collector", 0x1407AAA90), so recorded
 * commands may name an object that was already let go. Ours deletes at once: whoever records an object keeps it until the
 * list has been replayed.
 */
class ReferenceObject
{
public:
    ReferenceObject(void) = default;

    ReferenceObject(const ReferenceObject&) = delete;
    ReferenceObject& operator=(const ReferenceObject&) = delete;

    void AddRef(void) noexcept { ++m_RefCount; }

    void Release(void) noexcept
    {
        if (--m_RefCount == 0)
        {
            delete this;
        }
    }

protected:
    virtual ~ReferenceObject(void) = default;

private:
    std::atomic<int32_t> m_RefCount = 1;
};

using ObjectName = fnd::Text<32>; // every rhi object carries one, at +0x50

/** @brief Holds one reference. Ours: retail writes the same calls out by hand. */
template <typename T>
class RefPtr
{
public:
    RefPtr(void) = default;
    RefPtr(const RefPtr& Other) noexcept : m_pObject(Other.m_pObject)
    {
        if (m_pObject != nullptr)
        {
            m_pObject->AddRef();
        }
    }
    /** @brief A pointer to a derived class. */
    template <typename U>
        requires std::is_convertible_v<U*, T*>
    RefPtr(const RefPtr<U>& Other) noexcept : m_pObject(Other.Get())
    {
        if (m_pObject != nullptr)
        {
            m_pObject->AddRef();
        }
    }
    RefPtr(RefPtr&& Other) noexcept : m_pObject(std::exchange(Other.m_pObject, nullptr)) {}
    ~RefPtr(void) { Reset(); }

    RefPtr& operator=(RefPtr Other) noexcept
    {
        std::swap(m_pObject, Other.m_pObject);
        return *this;
    }

    /** @brief Takes over the reference an object was created with. */
    static RefPtr Adopt(T* Object) noexcept
    {
        RefPtr Result;
        Result.m_pObject = Object;

        return Result;
    }

    void Reset(void) noexcept
    {
        if (m_pObject != nullptr)
        {
            std::exchange(m_pObject, nullptr)->Release();
        }
    }

    T* Get(void) const noexcept { return m_pObject; }
    T* operator->(void) const noexcept { return m_pObject; }
    T& operator*(void) const noexcept { return *m_pObject; }
    explicit operator bool(void) const noexcept { return m_pObject != nullptr; }

private:
    T* m_pObject = nullptr;
};

} // namespace tp::rhi
