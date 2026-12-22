#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/DirectInputLighting.h"
#include "enlighten/MaterialBuffers.h"

namespace Enlighten
{

/**
 * @brief The light that leaves each cluster of a system, and behind them the nodes of the tree over the clusters: what the solver reads,
 * for far surfaces a node in place of its clusters. The fourth lane is how much the value has changed. The name is retail's (an error
 * text). The values follow it in memory: clusters, inner nodes, and one that stays 0.
 */
struct InputLightingBuffer
{
    Geo::GeoGuid m_SystemId;
    int32_t m_ClusterCount;
    uint32_t m_Size; // in bytes, this record included
    uint32_t m_Unknown18; // set to 0 by every sum
    PrecisionHint m_Precision;

    /** @brief 0xFFFFFFFF without a usable workspace. 0x140735AF0 (read). */
    static uint32_t GetSize(const InputWorkspace* Workspace, PrecisionHint Precision) noexcept;

    /** @brief Sets a buffer up in Memory, all dark. 0x1407356F0 (read). */
    static InputLightingBuffer* Create(void* Memory, const InputWorkspace& Workspace, PrecisionHint Precision) noexcept;

    void* GetValues(void) noexcept { return this + 1; }
    const void* GetValues(void) const noexcept { return this + 1; }

    /** @brief Clusters, inner nodes and the last one. */
    size_t GetValueCount(void) const noexcept;

    /** @brief The last sum hardly changed anything, all over the system: a new solve would look the same. 0x140738530 (read). */
    bool HasSettled(void) const noexcept;
};

static_assert(sizeof(InputLightingBuffer) == 32);

/** @brief What goes into the sum. */
struct IndirectInputLightingParameters
{
    const InputWorkspace* m_InputWorkspace;
    std::span<const IncidentLightingBuffer* const> m_DirectLighting; // one for each group of lights
    const IncidentLightingBuffer* m_BounceLighting;                  // from the solve before this one
    const IncidentLightingBuffer* m_SecondBounceLighting;            // null, or added to the first
    const AlbedoBuffer* m_Albedo;
    const EmissiveBuffer* m_Emissive;
    float m_BounceScale;
};

/**
 * @brief (bounce * scale + direct) * albedo + emissive for each cluster, then the nodes above. 0x14077D740 with 0x14076F0F0 (read); the
 * name is retail's. Retail has eight of these, for systems with and without emissive surfaces, transparent ones, and a second kind of
 * bounce. The game's systems always have the first and never the others, so this is the only one that runs.
 * @return false when the buffers do not fit together.
 */
bool DoIndirectInputLighting(const IndirectInputLightingParameters& Parameters, InputLightingBuffer& Output) noexcept;

/** @brief The nodes of the tree over the clusters: each is a weighted mean of those before it. 0x140736CC0 (read). */
void FillClusterTree(const InputWorkspaceHeader& Workspace, InputLightingBuffer& Lighting) noexcept;

} // namespace Enlighten
