#pragma once

#include <cstdint>

namespace snow
{

struct HitRates;

/** @brief How a blow stops the game when it meets. Part of what an action says of a blow. The names are ours; read in 0x1406A8B00. */
struct HitStopSpec
{
    float m_Seconds;
    float m_OtherSeconds; // of a second clock, whose reader is not known
    float m_Rate;         // how fast the time goes meanwhile: 0 stands still
    float m_OtherRate;
    float m_PauseFrames; // before that nothing moves at all
    uint8_t m_Unknown14;
    uint8_t m_bAlways; // whatever a script says about it
    uint8_t m_Filler[2];
};

static_assert(sizeof(HitStopSpec) == 24);

/**
 * @brief The moment for which everything stands still when a blow has met: actors, what they do to each other, and the camera. In retail a
 * part of the object at 0x144348610, which has no type information; the name is ours. Not built: that it comes and goes gently, as a script
 * can ask for (0x1403B1400).
 */
class HitStop
{
public:
    static HitStop& GetInstance(void);

    /** @brief 0x1406A8B00 and 0x1403B1570 (read). A later one takes the place of the one before. @param pRates null for none */
    void Start(const HitStopSpec& Spec, const HitRates* pRates) noexcept;

    /** @brief 0x1403AFD90 (read), by the time outside the game. */
    void Update(float Seconds) noexcept;

    /** @brief How fast the game goes now, 0 to 1. 0x14070E760 (read). */
    float GetRate(void) const noexcept;

    void Clear(void) noexcept { *this = HitStop(); }

private:
    HitStop(void) = default;

    float m_Seconds = 0.0f; // +0x128C4
    float m_Rate = 1.0f;    // +0x128CC
    float m_Pause = 0.0f;   // 0x14435AEE8
};

} // namespace snow
