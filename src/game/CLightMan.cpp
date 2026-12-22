#include "game/CLightMan.h"

#include <algorithm>

CLightMan& CLightMan::GetInstance(void)
{
    static CLightMan s_Instance;

    return s_Instance;
}

static void ClampColor(float (&Color)[4]) noexcept
{
    for (float& Channel : Color)
    {
        Channel = std::clamp(Channel, 0.0f, 1.0f);
    }
}

void CLightMan::Add(const PointLight& Light)
{
    ClampColor(m_PointLights.emplace_back(Light).m_Color);
}

void CLightMan::Add(const SpotLight& Light)
{
    ClampColor(m_SpotLights.emplace_back(Light).m_Color);
}

void CLightMan::Add(const RectangleLight& Light)
{
    const auto IsInGroup = [&Light](const RectangleLight& Other) { return Other.m_Group == Light.m_Group; };

    if (std::count_if(m_RectangleLights.begin(), m_RectangleLights.end(), IsInGroup) < static_cast<ptrdiff_t>(kMaxRectanglesInGroup))
    {
        ClampColor(m_RectangleLights.emplace_back(Light).m_Color);
    }
}

void CLightMan::AddBounced(const PointLight& Light)
{
    ClampColor(m_BouncedPointLights.emplace_back(Light).m_Color);
}

void CLightMan::SetGroupOn(uint8_t Group, bool IsOn) noexcept
{
    const uint16_t Bit = static_cast<uint16_t>(1u << Group);
    m_GroupsOn = static_cast<uint16_t>(IsOn ? m_GroupsOn | Bit : m_GroupsOn & ~Bit);
}

void CLightMan::Clear(void) noexcept
{
    m_PointLights.clear();
    m_SpotLights.clear();
    m_RectangleLights.clear();
    m_BouncedPointLights.clear();
    m_GroupsOn = 0;
}
