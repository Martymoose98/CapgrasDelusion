#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief How the giants with one eye fight (CActorGiantCycrops), out of the payload of snow_enemy_spec.bxon. The names are ours. */
struct CycropsSpec
{
    float m_TurnSpeed = 1.0f;                // +0x00, of the motions with which it turns: slot 326
    float m_FarReach = 45.0f;                // +0x04, metres: up to there it strikes, throwing something
    float m_SureDistance = 0.0f;             // +0x08: from there on it may come nearer instead,
    float m_ComesNearerPercent = 0.0f;       // +0x0C, this often
    float m_RoarNearest = 15.0f;             // +0x10, metres. The numbers here are those that retail takes without a file (0x1402D55D0)
    float m_RoarFarthest = 30.0f;            // +0x14
    float m_RoarPercent = 30.0f;             // +0x18: it roars instead of striking
    tp::fnd::RelPtr<char> m_SwingShake;      // +0x1C, of the camera, when its hand comes round
    float m_SwingShakeFrame = -1.0f;         // +0x20
    tp::fnd::RelPtr<char> m_BackSwingShake;  // +0x24
    float m_BackSwingShakeFrame = -1.0f;     // +0x28
    float m_ThrowAngle = 0.0f;               // +0x2C, degrees: up to there it throws at somebody on the other side, too
};

static_assert(offsetof(CycropsSpec, m_SwingShakeFrame) == 0x20 && sizeof(CycropsSpec) == 0x30);

/** @brief The payload of snow_enemy_spec.bxon, as far as it is read. The type id is the file's. */
struct EnemySpecPackage
{
    static constexpr uint32_t kTypeId = 0x095169A9;

    uint8_t m_Unknown00[0x2C];
    CycropsSpec m_Cycrops;
};

/** @brief The numbers that some classes of enemies have in a file and not in the tables of the scripts. The name is ours. */
class EnemySpecs
{
public:
    static EnemySpecs& GetInstance(void);

    /** @brief Asks for the file, which stays. */
    void LoadFiles(void);
    void Finalize(void) noexcept { m_File.Reset(); }

    /** @brief The file's, or what retail takes without it. */
    const CycropsSpec& GetCycrops(void) const noexcept;

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_File; // param/enemy/snow_enemy_spec
};

} // namespace snow
