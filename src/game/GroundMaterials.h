#pragma once

#include <cstdint>

#include "game/ActorEffects.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief What the ground of the levels is made of, as their collision has it. The names are those of the sounds. */
enum class GroundMaterial : uint32_t
{
    Stone = 0,
    WoodSmall_maybe = 1, // "woods"
    WoodLarge_maybe = 2, // "woodl"
    Soil = 3,
    Sand = 4,
    Grass = 5,
    Metal = 6,
    Gravel = 7,
    Water = 8,
    Snow = 9,
    Fence = 10,
    Carpet = 11,
    Rubble = 12,
    Demon_maybe = 13,
    Pipe = 14,
    Count = 15,
};

/** @brief What the scripts say about the ground of a map. The name is ours. */
struct GroundSettings
{
    float m_WaterHeight = 0.0f;       // 0x14435AF60, of the surface; the next map keeps it, as in retail
    bool m_bIgnoresWater = false;     // 0x14435AF64
    bool m_bHidesFootEffects = false; // 0x14435B01C
};

/**
 * @brief What a step sounds like on every ground, and what it stirs up: ground_material_app.bxon in param/xon/player_param. Motions name
 * a set, "nier010_foot_se_walk" and "nier010_foot_eff_walk" for example, and the floor under the foot decides. In retail a part of
 * snow::PlayableManager (its table is at +0x1140).
 */
class GroundMaterials
{
public:
    static GroundMaterials& GetInstance(void);

    /** @brief Asks for the table. */
    void LoadFiles(void);

    /** @brief The name of the sound; null for a set that is not there, and where nothing is to be heard. 0x14063CA60 (read). */
    const char* FindStepSound(const char* SetName, GroundMaterial Material) const noexcept;

    /** @brief The effect; null for a set that is not there, and where there is nothing to be seen. 0x14063C980 (read). */
    const EffectLook* FindEffect(const char* SetName, GroundMaterial Material) const noexcept;

    /** @brief The material of a floor, or the nearest that there is. */
    static GroundMaterial ToMaterial(int32_t Number) noexcept;

    GroundSettings& GetSettings(void) noexcept { return m_Settings; }
    const GroundSettings& GetSettings(void) const noexcept { return m_Settings; }

    /** @brief Part of 0x1407103A0 (read). */
    void EndMap(void) noexcept;

    void Finalize(void) noexcept { m_Files.Reset(); }

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    GroundSettings m_Settings;
};

} // namespace snow
