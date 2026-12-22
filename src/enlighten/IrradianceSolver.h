#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/IndirectInputLighting.h"
#include "enlighten/MaterialBuffers.h"
#include "enlighten/RadDataBlock.h"
#include "enlighten/SystemDataBlock.h"

namespace Enlighten
{

/** @brief The bits of a byte of RadiosityHeader::GetNeighbours: which square lies there, on the same surface. */
enum DirectionNeighbour : uint8_t
{
    DirectionNeighbour_Left = 0x01,
    DirectionNeighbour_Right = 0x02,
    DirectionNeighbour_Up = 0x04, // the row before
    DirectionNeighbour_Down = 0x08,
    DirectionNeighbour_UpLeft = 0x10,
    DirectionNeighbour_DownLeft = 0x20,
    DirectionNeighbour_UpRight = 0x40,
    DirectionNeighbour_DownRight = 0x80,
};

/**
 * @brief What a solver remembers between two solves of a lightmap: how much the light on each group of pixels has changed since the group
 * was solved. Lies in memory as retail has it: a float for each group, a hash and a scale.
 */
struct SolverHistory
{
    std::span<float> m_Values;

    static size_t GetCount(const RadiosityHeader& Radiosity) noexcept { return static_cast<size_t>(Radiosity.m_GroupCount) + 2; }
};

/** @brief One lightmap to solve. The members are named after what they do; retail's texts call the function SolveIrradianceTask. */
struct IrradianceTask
{
    const RadSystemCore* m_CoreSystem;
    std::span<const InputLightingBuffer* const> m_InputLighting; // for each system of the header; null where it is not loaded
    const InputLightingBuffer* m_Environment;                    // the sky's; null for a black one
    HalfColour* m_Irradiance;                                    // R16G16B16A16_FLOAT, linear
    int32_t m_IrradiancePitch;                                   // in pixels
    PackedColour* m_Directions;                                  // R8G8B8A8_UNORM: where the light comes from on the whole
    int32_t m_DirectionPitch;                                    // in pixels
    SolverHistory m_History;
    float m_OutputScale;
    float m_CoherenceThreshold; // groups whose light changes by a smaller part are left as they are; 0 or below solves all
    float m_LeastLight;         // added to a group's light before the change is divided by it, as 127ths; 0.0001 in the game
    bool m_bWithRebalancing;    // the fourth channel of the directions: below 1 where the light comes from the side
};

/** @brief The memory SolveIrradiance needs. Retail works it out when the data is made: RadSystemCore::m_RequiredWorkspaceSize. */
size_t GetIrradianceScratchSize(const RadSystemCore& CoreSystem) noexcept;

/**
 * @brief Works out a lightmap from the light of all clusters in reach: a colour for each pixel, and for each square of 2 by 2 pixels the
 * direction it comes from. 0x140762B40 with 0x14075E820, 0x140762FD0 and 0x140751FA0 (read).
 *
 * Retail has five more solvers behind the same door, for other data and for lightmaps that hold more than one colour; the game's settings
 * and files never lead to them. Of six texture formats only the game's is here, and of the two orders of its bytes.
 *
 * Retail also has the inner loops with fused multiply-adds, for processors with FMA4 (0x140971BF0, read): AMD's of 2011 to 2017 alone. All
 * others take the plain loops, which are the ones here.
 * @param Scratch starts at a multiple of 16.
 * @param SolvedPixels how many pixels were worked out anew.
 * @return null, or what is wrong with the task.
 */
const char* SolveIrradiance(const IrradianceTask& Task, std::span<uint8_t> Scratch, uint32_t& SolvedPixels) noexcept;

} // namespace Enlighten
