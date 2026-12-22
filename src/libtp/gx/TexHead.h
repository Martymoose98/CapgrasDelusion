#pragma once

#include <cstdint>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/rhi/Format.h"

namespace tp::gx
{

/** @brief The values of tpGxTexHead::m_Dimension. The names are ours. */
enum class TexDimension : uint8_t
{
    Tex1D = 0,
    Tex2D = 1,
    Tex3D = 2,
    Cube = 3,
};

/**
 * @brief The payload of a .rtex document: a texture's header. The type name and its id are retail's (the BXON header, 0x140892D20);
 * the field names are ours. Which field is which is read from the texture's creation, 0x1407DC580, unless a comment says otherwise.
 */
struct tpGxTexHead
{
    static constexpr uint32_t kTypeId = 0x2EA74106;
    static constexpr uint32_t kHasDataBit = 0x80000000;

    /** @brief One mip of one slice. The fields are inferred from the files: their values fit the formats (measured). */
    struct Subresource
    {
        uint64_t m_Offset; // from the texture's own first byte
        uint64_t m_RowPitch;
        uint64_t m_SlicePitch;
        uint32_t m_Width;
        uint32_t m_Height;
        uint32_t m_Depth;
        uint32_t m_RowCount; // rows of blocks for the BC formats
    };

    uint32_t m_Width;
    uint32_t m_Height;
    uint32_t m_Depth;
    uint32_t m_MipCount;
    uint32_t m_DataSize; // inferred
    uint32_t m_DataWord;
    uint8_t m_Kind; // 1 to 5: retail hands the pixels over when it creates the texture
    uint8_t m_Format;
    TexDimension m_Dimension;
    uint8_t m_bKeepAllMips; // 0: retail may leave out the largest mips to stay inside its texture budget
    uint32_t m_SubresourceCount;
    fnd::RelPtr<Subresource> m_Subresources;

    bool HasData(void) const noexcept { return (m_DataWord & kHasDataBit) != 0; }

    /** @brief Where the pixels begin in the PACK's data part. */
    uint32_t GetDataOffset(void) const noexcept { return m_DataWord & ~kHasDataBit; }

    /** @brief The format byte through retail's table at 0x140CE2D70 (read). Ours answers Unknown past the table's end. */
    rhi::Format GetFormat(void) const noexcept;

    /** @brief Whether the subresource table lies inside Bytes and every subresource inside the pixels. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxTexHead::Subresource) == 40);
static_assert(sizeof(tpGxTexHead) == 0x24);

/** @brief "1D", "2D", "3D" or "cube"; "?" for anything else. Ours. */
const char* GetDimensionName(TexDimension Value) noexcept;

} // namespace tp::gx
