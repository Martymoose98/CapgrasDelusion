#pragma once

#include <utility>

namespace tp::fnd
{

/**
 * @brief Keeps a T alive by counting. The name is retail's (RTTI: SharedHandle<tp::res::ResourcePack> and its Node). T counts with
 * AddHandle and ReleaseHandle and decides itself what happens at zero, as retail's Node does through its second virtual function.
 */
template <typename T>
class SharedHandle
{
public:
    SharedHandle(void) = default;
    explicit SharedHandle(T* Object) noexcept : m_pObject(Object) { Add(); }
    SharedHandle(const SharedHandle& Other) noexcept : m_pObject(Other.m_pObject) { Add(); }
    SharedHandle(SharedHandle&& Other) noexcept : m_pObject(std::exchange(Other.m_pObject, nullptr)) {}
    ~SharedHandle(void) { Reset(); }

    SharedHandle& operator=(SharedHandle Other) noexcept
    {
        std::swap(m_pObject, Other.m_pObject);
        return *this;
    }

    void Reset(void) noexcept
    {
        if (m_pObject != nullptr)
        {
            std::exchange(m_pObject, nullptr)->ReleaseHandle();
        }
    }

    T* Get(void) const noexcept { return m_pObject; }
    T* operator->(void) const noexcept { return m_pObject; }
    T& operator*(void) const noexcept { return *m_pObject; }
    explicit operator bool(void) const noexcept { return m_pObject != nullptr; }

private:
    void Add(void) noexcept
    {
        if (m_pObject != nullptr)
        {
            m_pObject->AddHandle();
        }
    }

    T* m_pObject = nullptr;
};

} // namespace tp::fnd
