#include "libtp/gx/TexHead.h"

#include <cstdlib>

namespace tp::gx
{

static constexpr uint32_t kFormatOfTexFormat[] = { // 0x140CE2D70
    1,  4,  7,  10, 13, 18, 23, 28, 29, 33, 37, 44, 45, 46, 47, // uncompressed
    52, 53, 54, 55, 56, 57, 58, 60, 62, 63, 64, 65,             // BC1 to BC7
};

rhi::Format tpGxTexHead::GetFormat(void) const noexcept
{
    return m_Format < _countof(kFormatOfTexFormat) ? static_cast<rhi::Format>(kFormatOfTexFormat[m_Format]) : rhi::Format::Unknown;
}

bool tpGxTexHead::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    const Subresource* First = m_Subresources.Get();

    if (!Bytes.ContainsArray(First, m_SubresourceCount))
    {
        return false;
    }

    for (uint32_t Index = 0; Index < m_SubresourceCount; ++Index)
    {
        const Subresource& Part = First[Index];

        // Each test keeps the next one's product inside 64 bits.
        if (Part.m_Offset > m_DataSize || Part.m_SlicePitch > m_DataSize || Part.m_SlicePitch * Part.m_Depth > m_DataSize - Part.m_Offset ||
            Part.m_RowPitch > m_DataSize || Part.m_RowPitch * Part.m_RowCount > Part.m_SlicePitch)
        {
            return false;
        }
    }

    return true;
}

const char* GetDimensionName(TexDimension Value) noexcept
{
    switch (Value)
    {
    case TexDimension::Tex1D:
        return "1D";
    case TexDimension::Tex2D:
        return "2D";
    case TexDimension::Tex3D:
        return "3D";
    case TexDimension::Cube:
        return "cube";
    default:
        return "?";
    }
}

} // namespace tp::gx
