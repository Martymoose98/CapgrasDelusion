#pragma once

#include <cstdint>
#include <vector>

/**
 * @brief The places of a map where the sun reaches the ground: the scripts name areas, and shades lose life in them. The object is at
 * 0x1412072A0, without type information; the name is that of the scripts' commands.
 */
class ShineAreas
{
public:
    static ShineAreas& GetInstance(void);

    /**
     * @brief 0x1403BF810 (read).
     * @param Area its number in the tables of the scripts
     * @param Rate the part of all of a shade's life that it takes in a second
     */
    void Set(int32_t Area, float Rate);

    /** @brief 0x1403BFC90 (read). */
    void Remove(int32_t Area) noexcept;

    /** @brief Then the light is everywhere but in them, with the rate of the last one. _ReverseShineArea, 0x1406F3520 (read). */
    void Reverse(void) noexcept { m_bIsReversed = !m_bIsReversed; }

    /** @brief Whoever is alive and in the light burns. 0x1403BFA40 (read). */
    void Update(float Seconds) const;

    /** @brief At the end of a map. */
    void Clear(void) noexcept;

private:
    struct Shine
    {
        int32_t m_Area = 0;
        float m_Rate = 0.0f;
    };

    std::vector<Shine> m_Areas;
    bool m_bIsReversed = false; // +0xC38
};
