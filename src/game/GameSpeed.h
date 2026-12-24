#pragma once

#include <cstdint>

namespace snow
{

/**
 * @brief How fast an action lets the game go, for a while: slowly when a guard breaks. In retail snow::command::GameSpeed::Work, on the
 * clocks from 0x144B1D3EC on; the class is ours. That the camera keeps its own time is inferred.
 */
class GameSpeed
{
public:
    /** @brief When it is over by itself, and the game goes as fast as before. */
    enum class Until : uint8_t
    {
        Action = 0,
        State = 1,
    };

    static GameSpeed& GetInstance(void);

    /** @brief From the speed that it has to another one. 0x14067BCB0 and 0x1405625A0 (read), but for how it goes there: evenly is ours. */
    void Start(float Rate, float Seconds, Until End) noexcept;

    /** @brief At once: inferred. The end of the state ends what goes until the end of the action, too. */
    void End(Until Which) noexcept;

    /** @brief By the time outside the game. */
    void Update(float Seconds) noexcept;

    float GetRate(void) const noexcept { return m_Rate * m_LastingRate; }

    /** @brief A factor that a script sets, and that only another takes back. 0x144B1D360 (read). */
    void SetLastingRate(float Value) noexcept { m_LastingRate = Value; }

private:
    GameSpeed(void) = default;

    float m_Rate = 1.0f;
    float m_Goal = 1.0f;
    float m_Seconds = 0.0f; // that are left
    Until m_Until = Until::Action;
    float m_LastingRate = 1.0f;
};

} // namespace snow
