#pragma once

#include <chrono>

namespace capgras
{

/** @brief How long something takes. */
class Stopwatch
{
public:
    double GetSeconds(void) const { return std::chrono::duration<double>(Clock::now() - m_Start).count(); }

    /** @brief The seconds so far; from here on it counts again. */
    double Restart(void)
    {
        const Clock::time_point Now = Clock::now();
        const double Seconds = std::chrono::duration<double>(Now - m_Start).count();
        m_Start = Now;

        return Seconds;
    }

private:
    using Clock = std::chrono::steady_clock;

    Clock::time_point m_Start = Clock::now();
};

} // namespace capgras
