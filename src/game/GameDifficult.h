#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief What one difficulty changes: factors, but for the last bytes. The names are ours, by who asks (docs/formats/combat.md). */
struct DifficultParam
{
    float m_PlayerLife;    // the full one
    float m_MagicRecovery; // how fast it comes back
    float m_Unknown08;     // slot 119 of the player

    /** @brief Enemies that come out of the maps' tables. */
    struct Enemy
    {
        float m_Life;
        float m_Attack;
        float m_Endurance;
    };

    Enemy m_Enemy;     // +0x0C
    Enemy m_LateEnemy; // +0x18, once a bit of the story is set
    float m_LieLeast;  // +0x24, a factor for how long enemies lie on the ground, drawn between
    float m_LieMost;   // these two: 0x14065F7D0 and 0x14065F750
    float m_Unknown2C[2];
    float m_MarkerSeconds;   // +0x34, a factor for how long the marks of ActionMarkers stay: 0x14065F6D0
    float m_AttackWish;      // +0x38, a factor for how much enemies want to strike: 0x14065F650
    float m_AttackWishLeast; // and the least of it, in percent: 0x14065F5D0
    float m_Unknown40[6];
    float m_ItemRate; // +0x58, a factor for how often somebody leaves something: 0x14065FA50
    float m_WordRate; // +0x5C, the same for words: 0x14065FDE0
    float m_Unknown60[2];
    uint8_t m_Unknown68[2]; // switches, all of these
    uint8_t m_bStrikesLying; // +0x6A: small shades wait no longer when the player lies there, or when they are in a rage: 0x140660200
    uint8_t m_Unknown6B[5];
};

static_assert(offsetof(DifficultParam, m_LateEnemy) == 0x18 && offsetof(DifficultParam, m_bStrikesLying) == 0x6A);
static_assert(sizeof(DifficultParam) == 112);

/** @brief The payload of game_difficult.bxon in param/xon/game_difficult. The type name and id are the file's. */
struct DifficultParamPackage
{
    static constexpr uint32_t kTypeId = 0xE65F0679;
    static constexpr uint32_t kLevels = 3;

    DifficultParam m_Levels[kLevels];
    DifficultParam m_Special; // is multiplied on top in one case, 0x1403B3C00, which is not built
};

/** @brief How hard the game is. Class name and singleton from RTTI; there is one, at 0x142B62AF8. */
class GameDifficult
{
public:
    /** @brief As the save has it: SystemSaveData::m_Difficulty. */
    enum class Level : uint32_t
    {
        Easy,
        Normal,
        Hard,
    };

    static GameDifficult& GetInstance(void);

    /** @brief 0x14065FE60 (read), when the scene of the game is made. */
    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }

    /** @brief In retail everybody asks the save (0x1411FDFA8). */
    void SetLevel(Level Value) noexcept { m_Level = Value; }
    Level GetLevel(void) const noexcept { return m_Level; }

    /** @brief The numbers of the level that is chosen: 28 functions from 0x14065F2D0 on (read). Without the file nothing is changed. */
    const DifficultParam& Get(void) const noexcept;

    /** @brief Lets go of the file, before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept { m_Files = {}; }

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    Level m_Level = Level::Normal;
};

} // namespace snow
