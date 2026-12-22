#pragma once

#include <cstdint>

#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

class CActor;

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

/**
 * @brief What a step sounds like on every ground: ground_material_app.bxon in param/xon/player_param. Motions name a set,
 * "nier010_foot_se_walk" for example, and the floor under the foot decides. In retail a part of snow::PlayableManager (its table is at
 * +0x1140).
 */
class GroundMaterials
{
public:
    static GroundMaterials& GetInstance(void);

    /** @brief Asks for the table. */
    void LoadFiles(void);

    /** @brief The name of the sound; null for a set that is not there, and where nothing is to be heard. 0x14063CA60 (read). */
    const char* FindStepSound(const char* SetName, GroundMaterial Material) const noexcept;

    /** @brief A step of somebody on the floor where it stands. The sound's part of 0x1406C3100 (read). */
    void PlayStep(CActor& Actor, const char* SetName) const;

    void Finalize(void) noexcept { m_Files.Reset(); }

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};

} // namespace snow
