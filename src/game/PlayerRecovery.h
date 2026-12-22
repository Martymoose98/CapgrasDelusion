#pragma once

class CPlayerParam;

namespace snow
{

struct StatusSpecLevel;

/**
 * @brief How life, magic and guard of somebody who is played come back over time. At +0x60788 of the player, 0x140544150 (read); the type
 * information does not name it, so the name is ours. In the game's data the life of nobody comes back by itself.
 */
class PlayerRecovery
{
public:
    /** @brief One of the three. It comes back only after a pause, which begins anew whenever it is stopped. */
    struct Gauge
    {
        bool m_bComesBack = true;
        float m_Carry = 0.0f; // of whole numbers: what is not enough for the next one
        float m_Seconds = 0.0f;
    };

    /**
     * @param Level the numbers of the player's level
     * @param IsAble false for the dead, and as long as a script does not want it
     * @param IsMagicFree whether no magic is held or prepared
     */
    void Update(float Seconds, CPlayerParam& Numbers, const StatusSpecLevel& Level, bool IsAble, bool IsMagicFree) noexcept;

    Gauge& GetLife(void) noexcept { return m_Life; }
    Gauge& GetGuard(void) noexcept { return m_Guard; }

    /** @brief Has no magic left for the next shot, until some of it has come back. +0x2C, 0x140544120 (read). */
    void SetSpent(void) noexcept { m_bIsSpent = true; }
    bool IsSpent(void) const noexcept { return m_bIsSpent; }

private:
    Gauge m_Life;  // +0x08
    Gauge m_Magic; // +0x14
    Gauge m_Guard; // +0x20
    bool m_bIsSpent = false;
};

} // namespace snow
