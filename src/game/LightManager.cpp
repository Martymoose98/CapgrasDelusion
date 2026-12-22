#include "game/LightManager.h"

#include <algorithm>

LightManager& LightManager::GetInstance(void)
{
    static LightManager s_Instance;

    return s_Instance;
}

static void ClampColor(float (&Color)[4]) noexcept
{
    for (float& Channel : Color)
    {
        Channel = std::clamp(Channel, 0.0f, 1.0f);
    }
}

void LightManager::Add(const PointLight& Light)
{
    ClampColor(m_PointLights.emplace_back(Light).m_Color);
}

void LightManager::Add(const SpotLight& Light)
{
    ClampColor(m_SpotLights.emplace_back(Light).m_Color);
}

void LightManager::SetGroupOn(uint8_t Group, bool IsOn) noexcept
{
    const uint16_t Bit = static_cast<uint16_t>(1u << Group);
    m_GroupsOn = static_cast<uint16_t>(IsOn ? m_GroupsOn | Bit : m_GroupsOn & ~Bit);
}

void LightManager::Clear(void) noexcept
{
    m_PointLights.clear();
    m_SpotLights.clear();
    m_GroupsOn = 0;
}
