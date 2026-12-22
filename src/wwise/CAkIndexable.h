#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <vector>

/**
 * @brief Something out of a bank that is found by its number and lives as long as somebody holds it. In retail the number is at +0x10
 * and the count at +0x14 (read in 0x1409BCC90); an object that several banks bring exists once.
 */
class CAkIndexable
{
public:
    explicit CAkIndexable(uint32_t Id) noexcept : m_Id(Id) {}
    virtual ~CAkIndexable(void) = default;

    CAkIndexable(const CAkIndexable&) = delete;
    CAkIndexable& operator=(const CAkIndexable&) = delete;

    uint32_t GetId(void) const noexcept { return m_Id; }

    void AddRef(void) noexcept { ++m_RefCount; }

    /** @brief True when that was the last one; the index then deletes the object. */
    bool Release(void) noexcept { return --m_RefCount == 0; }

private:
    uint32_t m_Id;
    std::atomic<int32_t> m_RefCount = 1;
};

/** @brief One of the tables of CAkAudioLibIndex: objects of a kind by number, behind a lock of its own (0x14098E050, read). */
template <typename T>
class CAkIndexItem
{
public:
    ~CAkIndexItem(void)
    {
        for (const auto& [Id, Object] : m_Objects)
        {
            delete Object;
        }
    }

    /** @brief Null when there is none; else held once more. */
    T* FindAndAddRef(uint32_t Id)
    {
        const std::lock_guard Lock(m_Mutex);
        const auto Found = m_Objects.find(Id);

        if (Found == m_Objects.end())
        {
            return nullptr;
        }

        Found->second->AddRef();

        return Found->second;
    }

    /** @brief The same without holding it, for what cannot go away meanwhile. */
    T* Find(uint32_t Id) const
    {
        const std::lock_guard Lock(m_Mutex);
        const auto Found = m_Objects.find(Id);

        return Found != m_Objects.end() ? Found->second : nullptr;
    }

    /** @brief Takes an object that is held by its maker. */
    void Add(T* Object)
    {
        const std::lock_guard Lock(m_Mutex);
        m_Objects.insert_or_assign(Object->GetId(), Object);
    }

    void Release(T* Object)
    {
        const std::lock_guard Lock(m_Mutex);

        if (Object->Release())
        {
            m_Objects.erase(Object->GetId());
            delete Object;
        }
    }

    /** @brief For every object, in no order. None may go away meanwhile. */
    template <typename Function>
    void ForEach(const Function& Visit) const
    {
        std::vector<T*> Objects;

        {
            const std::lock_guard Lock(m_Mutex);

            for (const auto& [Id, Object] : m_Objects)
            {
                Objects.push_back(Object);
            }
        }

        for (T* Object : Objects)
        {
            Visit(*Object);
        }
    }

    size_t GetCount(void) const
    {
        const std::lock_guard Lock(m_Mutex);

        return m_Objects.size();
    }

private:
    mutable std::mutex m_Mutex;
    std::unordered_map<uint32_t, T*> m_Objects;
};
