#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/PreparedLight.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief Hands out pieces of a buffer one after the other. Ours. */
class ScratchMemory
{
public:
    static constexpr size_t kAlignment = 16;

    /** @param Buffer has to start at a multiple of 16. */
    explicit ScratchMemory(std::span<uint8_t> Buffer) noexcept : m_pNext(Buffer.data()), m_Left(Buffer.size()) {}

    /** @brief Null when nothing is left. */
    template <typename T>
    T* Take(size_t Count) noexcept
    {
        static_assert(alignof(T) <= kAlignment);
        const size_t Size = GetSize<T>(Count);

        if (Size > m_Left)
        {
            return nullptr;
        }

        auto* First = reinterpret_cast<T*>(m_pNext);
        m_pNext += Size;
        m_Left -= Size;

        return First;
    }

    template <typename T>
    static constexpr size_t GetSize(size_t Count) noexcept
    {
        return (Count * sizeof(T) + kAlignment - 1) / kAlignment * kAlignment;
    }

private:
    uint8_t* m_pNext;
    size_t m_Left;
};

/** @brief The lights of one kind that reach something. */
template <typename Light>
struct LightGroup
{
    const Light** m_Lights = nullptr;
    uint32_t m_Count = 0;

    std::span<const Light* const> Get(void) const noexcept { return { m_Lights, m_Count }; }
};

/** @brief A box, and between which directions the normals of the samples in it lie. */
struct SampleBounds
{
    Float4 m_Min;
    Float4 m_Max;
    Float4 m_FirstNormal; // of each axis the one end
    Float4 m_LastNormal;  // and the other; which of them is higher is open
};

/**
 * @brief The lights that reach a system, 32 of its clusters, or one cluster: each list is picked from the one before. Retail keeps the
 * place of every light in the game's own list beside it (0x1407755A0, read) and uses that only for finding its shadow, which is done when
 * the lights are prepared; it is left out here.
 */
class LightList
{
public:
    LightGroup<PreparedSpotlight> m_Spotlights;
    LightGroup<PreparedPointLight> m_PointLights;
    LightGroup<PreparedDirectionalLight> m_DirectionalLights;
    LightGroup<PreparedRectangleLight> m_RectangleLights;
    LightGroup<PreparedBoxSpotlight> m_BoxSpotlights;

    /**
     * @brief Sorts the lights by kind and prepares them. 0x1407755A0, 0x140772360, 0x140772250, 0x140772180, 0x1407720D0 and 0x140772460
     * (read), in one.
     * @param Visibility a shadow for each light, null for none, kLightIsOff for a light to leave out.
     */
    bool Prepare(std::span<const InputLightBase* const> Lights, const uint8_t* const* Visibility, ScratchMemory& Memory) noexcept;

    /** @brief Those of All that reach the system's box. 0x140784300, 0x140785050 and the middle of 0x14076BE80 (read). */
    bool PickForSystem(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept;

    /** @brief The same for a block of clusters: rough and fast. 0x140783850, 0x140784F30 and in 0x14076BE80 (read). */
    bool PickForBlock(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept;

    /** @brief The same for a cluster. 0x140784020, 0x140783730 and 0x140784590 (read). */
    bool PickForCluster(const LightList& All, const SampleBounds& Bounds, ScratchMemory& Memory) noexcept;

    bool IsEmpty(void) const noexcept { return m_DirectionalLights.m_Count == 0 && IsDirectionalOnly(); }

    /** @brief No light has a place, so the places of the samples do not count. */
    bool IsDirectionalOnly(void) const noexcept
    {
        return m_Spotlights.m_Count + m_PointLights.m_Count + m_RectangleLights.m_Count + m_BoxSpotlights.m_Count == 0;
    }

    /** @brief One of them has InputLightBase::m_bAlwaysSolve set. */
    bool HasAlwaysSolve(void) const noexcept;

    /**
     * @brief A number that changes with the lights or their shadows. 0x1407737E0, 0x140782C10, 0x140782E00 and 0x140782EF0 (read).
     * @param VisibilitySize in bytes, of a shadow with a bit for each sample.
     */
    uint32_t GetHash(uint32_t ClusterCount, uint32_t VisibilitySize) const noexcept;

    /** @brief The memory that preparing these lights takes, and three lists of them. */
    static size_t GetScratchSize(std::span<const InputLightBase* const> Lights) noexcept;

    /** @brief In place of a shadow: the light does not shine on this system. */
    static inline const uint8_t* const kLightIsOff = reinterpret_cast<const uint8_t*>(uintptr_t{ 1 });
};

} // namespace Enlighten
