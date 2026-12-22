#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/GeoGuid.h"
#include "enlighten/InputLight.h"
#include "enlighten/RadDataBlock.h"
#include "enlighten/SystemDataBlock.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief How exact light is kept. The numbers are retail's (0x140735BA0, read), its name for them m_InputLightingPrecisionHint. */
enum class PrecisionHint : uint32_t
{
    Full = 0, // four floats; what the game uses
    Half = 1, // four half floats
};

/** @brief 0x140735BA0 (read). */
size_t GetLightValueSize(PrecisionHint Precision) noexcept;

/** @brief Puts a value into an array of either kind, and takes it out again. */
void StoreLightValue(void* Values, size_t Index, PrecisionHint Precision, Float4 Value) noexcept;
Float4 LoadLightValue(const void* Values, size_t Index, PrecisionHint Precision) noexcept;

/** @brief The workspace's data, or null when it has none or it is of another kind. The checks of 0x140731350 and others (read). */
const InputWorkspaceHeader* GetInputWorkspaceHeader(const InputWorkspace* Workspace) noexcept;

/**
 * @brief The light that falls straight onto each cluster of a system, from one group of lights. The name is retail's (an allocation's
 * text). The values follow it in memory.
 */
struct IncidentLightingBuffer
{
    Geo::GeoGuid m_SystemId;
    int32_t m_ClusterCount;
    uint32_t m_LastHash; // of the lights, for the solve before this one
    uint32_t m_Hash;
    PrecisionHint m_Precision;

    /** @brief For the values too; 0xFFFFFFFF without a usable workspace. 0x140731350 (read), whose errors go to a log. */
    static uint32_t GetSize(const InputWorkspace* Workspace, PrecisionHint Precision) noexcept;

    /** @brief Sets a buffer up in Memory, all dark. 0x140736820 with 0x140731400 and 0x140735470 (read). */
    static IncidentLightingBuffer* Create(void* Memory, const InputWorkspace& Workspace, PrecisionHint Precision) noexcept;

    void* GetValues(void) noexcept { return this + 1; }
    const void* GetValues(void) const noexcept { return this + 1; }

    /** @brief The last solve changed something. */
    bool HasChanged(void) const noexcept { return m_LastHash != m_Hash; }
};

static_assert(sizeof(IncidentLightingBuffer) == 32);

/** @brief The size in bytes of a light's shadow on a system, by the kind of light. 0x140735C50 (read). */
uint32_t CalcLightVisibilitySize(const InputWorkspace& Workspace, InputLightType Type) noexcept;

/** @brief The name is retail's (an error text). */
struct DirectInputLightingParameters
{
    const InputWorkspace* m_InputWorkspace;
    std::span<const InputLightBase* const> m_Lights;
    const uint8_t* const* m_LightVisibility; // for each light: a shadow, null, or LightList::kLightIsOff
    IncidentLightingBuffer* m_LightingBuffer;
};

/** @brief The memory DoDirectInputLighting needs for some lights. Retail works it out inside 0x14077E9D0. */
size_t GetDirectInputLightingScratchSize(std::span<const InputLightBase* const> Lights) noexcept;

/**
 * @brief Works out the light on each cluster, or nothing if neither lights nor shadows are other than the last time. 0x14076BE80 (read);
 * the name is retail's.
 * @param Scratch starts at a multiple of 16.
 * @return false when the scratch memory is too small.
 */
bool DoDirectInputLighting(const DirectInputLightingParameters& Parameters, std::span<uint8_t> Scratch) noexcept;

} // namespace Enlighten
