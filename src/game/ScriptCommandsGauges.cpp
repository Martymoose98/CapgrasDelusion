#include "game/BattleGauges.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"

/**
 * @file
 * @brief The commands for the gauges over a map. Most scripts call them through two functions of the common one, which open or close all
 * of them. The number that the first two get is not used (0x1400CD2A0, read).
 */

/** @brief 0x1406EE590 (read). */
static void OpenPlayerLifeGauge(ScriptCall&)
{
    BattleGauges::GetInstance().OpenPlayerLife();
}

/** @brief 0x1406E5DD0 (read). */
static void ClosePlayerLifeGauge(ScriptCall&)
{
    BattleGauges::GetInstance().ClosePlayerLife();
}

/** @brief 0x1406EE5C0 (read). */
static void OpenPlayerMagicGauge(ScriptCall&)
{
    BattleGauges::GetInstance().OpenPlayerMagic();
}

/** @brief 0x1406E5DE0 (read). */
static void ClosePlayerMagicGauge(ScriptCall&)
{
    BattleGauges::GetInstance().ClosePlayerMagic();
}

/** @brief The second number is the boss's among the actors of the script; below 0 it is still the last one. 0x1406EE340 (read). */
static void OpenBossLifeGauge(ScriptCall& Call)
{
    const int32_t Number = Call.GetInt(1);

    BattleGauges::GetInstance().OpenBossLife(Number >= 0 ? ScriptActors::GetInstance().Find(Number) : nullptr);
}

/** @brief 0x1406E5CE0 (read). */
static void CloseBossLifeGauge(ScriptCall&)
{
    BattleGauges::GetInstance().CloseBossLife();
}

/** @brief 0x140706550 (read), which also starts the counters of blows and the help for the buttons anew: they are not built. */
static void SetVisiblePlayerGauge(ScriptCall& Call)
{
    BattleGauges::GetInstance().SetPlayerShown(Call.GetInt(0) != 0);
}

static constexpr ScriptCommand kCommands[] = {
    { "_CloseBossLifeGauge", &CloseBossLifeGauge },       { "_ClosePlayerLifeGauge", &ClosePlayerLifeGauge },
    { "_ClosePlayerMagicGauge", &ClosePlayerMagicGauge }, { "_OpenBossLifeGauge", &OpenBossLifeGauge },
    { "_OpenPlayerLifeGauge", &OpenPlayerLifeGauge },     { "_OpenPlayerMagicGauge", &OpenPlayerMagicGauge },
    { "_SetVisiblePlayerGauge", &SetVisiblePlayerGauge },
};

std::span<const ScriptCommand> GetGaugeCommands(void) noexcept
{
    return kCommands;
}
