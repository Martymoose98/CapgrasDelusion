#pragma once

#include <cstddef>
#include <cstdint>

#include "enlighten/GeoGuid.h"
#include "enlighten/SystemDataBlock.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief What a system's clusters are made of, a value for each. Two kinds; the names are retail's (its error texts). */
template <typename T>
struct ClusterBuffer
{
    Geo::GeoGuid m_SystemId;
    int32_t m_ClusterCount;
    int32_t m_DataOffset; // from this record
    uint32_t m_Unknown18;
    uint32_t m_Unknown1C;

    const T* GetValues(void) const noexcept { return reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(this) + m_DataOffset); }
    T* GetValues(void) noexcept { return reinterpret_cast<T*>(reinterpret_cast<uint8_t*>(this) + m_DataOffset); }

    /** @brief 0xFFFFFFFF without a usable workspace. 0x140729DD0 and 0x140729E50 (read). */
    static uint32_t GetSize(const InputWorkspace* Workspace) noexcept;

    /** @brief Sets a buffer up in Memory, all 0; null without a usable workspace. 0x14072B8C0 and 0x14072B970 (read). */
    static ClusterBuffer* Create(const InputWorkspace* Workspace, void* Memory) noexcept;
};

/** @brief A colour in 8 bits a channel; red, green and blue are square roots of what they stand for. */
struct PackedColour
{
    uint8_t m_Red;
    uint8_t m_Green;
    uint8_t m_Blue;
    uint8_t m_Alpha;

    /** @brief The first three lanes squared again. Inline in 0x14076F0F0 (read). */
    Float4 Unpack(void) const noexcept;

    /** @brief Inline in 0x140725FA0 (read). */
    static PackedColour Pack(Float4 Colour) noexcept;
};

/** @brief Four half floats. */
struct HalfColour
{
    uint16_t m_Values[4];
};

using AlbedoBuffer = ClusterBuffer<PackedColour>;
using EmissiveBuffer = ClusterBuffer<HalfColour>;

static_assert(sizeof(AlbedoBuffer) == 32);
static_assert(sizeof(EmissiveBuffer) == 32);

/** @brief A picture of a system's surface, of the size of its lightmap: red, green, blue and alpha, a byte each. */
struct TextureParams
{
    const uint8_t* m_Pixels;
    int32_t m_Width;
    int32_t m_Height;
    int32_t m_RowPitch;
};

/**
 * @brief Gives each cluster the mean colour of its samples. 0x14072D7D0 with 0x140725FA0 and 0x140726D20 (read); the name is retail's.
 *
 * Retail also has a workspace in which materials can be given a colour of their own, to be taken instead of the picture's. No material of
 * the game has one (inferred: nothing was seen to set that flag), so it is not built.
 */
bool InitialiseAlbedoBufferFromTexture(const ClusterAlbedoWorkspaceMaterialData& Materials, const TextureParams& Texture,
                                       AlbedoBuffer& Albedo) noexcept;

/**
 * @brief The same for the light that the surfaces give off. The picture's alpha says how bright a texel is. 0x14072D970 with 0x140726440
 * and 0x140726DE0 (read); the name is retail's.
 * @param FixedPointMaximum how bright an alpha of 255 is; above 0.
 */
bool InitialiseEmissiveBufferFromTexture(const ClusterAlbedoWorkspaceMaterialData& Materials, const TextureParams& Texture,
                                         float FixedPointMaximum, EmissiveBuffer& Emissive) noexcept;

} // namespace Enlighten
