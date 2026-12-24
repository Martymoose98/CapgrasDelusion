#pragma once

#include <memory>
#include <string>
#include <unordered_map>

#include "wwise/AkTransform.h"
#include "wwise/AkTypes.h"

/**
 * @brief Something in the game that makes sounds, or hears them. After Wwise's class of that name (88 bytes, 0x1409B0F00, read). In retail
 * it can be in several places and be heard by several listeners; the game does neither.
 */
class CAkRegisteredObj
{
public:
    CAkRegisteredObj(AkGameObjectId Id, std::string Name) : m_Id(Id), m_Name(std::move(Name)) {}

    AkGameObjectId GetId(void) const noexcept { return m_Id; }
    const std::string& GetName(void) const noexcept { return m_Name; }

    /** @brief At the origin until the game says something else. */
    const AkTransform& GetTransform(void) const noexcept { return m_Transform; }
    void SetTransform(const AkTransform& Transform) noexcept { m_Transform = Transform; }

    /** @brief How much higher than usual all of its sounds are, 1200 to the octave. Ours. */
    float GetPitchCents(void) const noexcept { return m_PitchCents; }
    void SetPitchCents(float Cents) noexcept { m_PitchCents = Cents; }

private:
    AkGameObjectId m_Id; // +0x48
    std::string m_Name;  // retail keeps it only in builds that can be watched from outside
    AkTransform m_Transform;
    float m_PitchCents = 0.0f;
};

/** @brief All objects the game has named. What still sounds keeps its object, even when the game has taken it back. */
class CAkRegistryMgr
{
public:
    /** @brief A number that is there already stays as it is. 0x1409B0F00 (read). */
    void RegisterObject(AkGameObjectId Id, const std::string& Name)
    {
        if (!m_Objects.contains(Id))
        {
            m_Objects.emplace(Id, std::make_shared<CAkRegisteredObj>(Id, Name));
        }
    }

    void UnregisterObject(AkGameObjectId Id) { m_Objects.erase(Id); } // 0x1409B1FE0 (read)
    void UnregisterAll(void) { m_Objects.clear(); }                   // 0x1409B1E20 (inferred)

    template <typename Function>
    void ForEach(const Function& Visit) const
    {
        for (const auto& [Id, Object] : m_Objects)
        {
            Visit(*Object);
        }
    }

    /** @brief Null when there is none. 0x1409B0C90 (read). */
    std::shared_ptr<CAkRegisteredObj> Find(AkGameObjectId Id) const
    {
        const auto Found = m_Objects.find(Id);

        return Found != m_Objects.end() ? Found->second : nullptr;
    }

private:
    std::unordered_map<AkGameObjectId, std::shared_ptr<CAkRegisteredObj>> m_Objects;
};
