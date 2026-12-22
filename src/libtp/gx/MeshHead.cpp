#include "libtp/gx/MeshHead.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace tp::gx
{

// The numbers of tp::rhi's formats that vertices use (0x14079E270).
static constexpr rhi::Format kFloat4 = static_cast<rhi::Format>(1);
static constexpr rhi::Format kFloat3 = static_cast<rhi::Format>(4);
static constexpr rhi::Format kFloat2 = static_cast<rhi::Format>(7);
static constexpr rhi::Format kFloat1 = static_cast<rhi::Format>(10);
static constexpr rhi::Format kHalf2 = static_cast<rhi::Format>(18);
static constexpr rhi::Format kUnorm8x4 = static_cast<rhi::Format>(28);
static constexpr rhi::Format kUint8x4 = static_cast<rhi::Format>(30);
static constexpr rhi::Format kSnorm8x4 = static_cast<rhi::Format>(31);

struct StreamLayout
{
    rhi::Format m_Format;
    uint32_t m_Stride;
};

rhi::Format GetStreamFormat(MeshSemantic Semantic, uint32_t Stride) noexcept
{
    static constexpr StreamLayout kLayouts[] = { // 0x140CF1028 and 0x140CF1068
        { kFloat3, 12 }, { kSnorm8x4, 4 }, { kSnorm8x4, 4 }, { kUnorm8x4, 4 },
        { kHalf2, 4 },   { kUint8x4, 4 },  {},               { kFloat2, 8 },
    };
    static constexpr StreamLayout kWeights[] = { { kFloat1, 4 }, { kFloat2, 8 }, { kFloat3, 12 }, { kFloat4, 16 } }; // 0x140CF10A8

    if (Semantic == MeshSemantic::BoneWeight)
    {
        const auto IsRight = [Stride](const StreamLayout& Layout) { return Layout.m_Stride == Stride; };
        const auto Found = std::find_if(std::begin(kWeights), std::end(kWeights), IsRight);

        return Found != std::end(kWeights) ? Found->m_Format : rhi::Format::Unknown;
    }

    const size_t Index = static_cast<size_t>(Semantic);

    return Index < _countof(kLayouts) && kLayouts[Index].m_Stride == Stride ? kLayouts[Index].m_Format : rhi::Format::Unknown;
}

/** @brief Whether Count records of Size bytes at Offset stay inside Total bytes. */
static bool IsInside(uint64_t Offset, uint32_t Count, uint32_t Size, uint64_t Total) noexcept
{
    return Offset <= Total && uint64_t{ Count } * Size <= Total - Offset;
}

bool tpGxMeshHead::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    if (!Bytes.ContainsArray(m_Bones.Get(), m_BoneCount) || !Bytes.ContainsArray(m_Shapes.Get(), m_ShapeCount) ||
        !Bytes.ContainsArray(m_Materials.Get(), m_MaterialCount) || !Bytes.ContainsArray(m_SubMeshes.Get(), m_SubMeshCount) ||
        !Bytes.ContainsArray(m_SkinBones.Get(), m_SkinBoneCount))
    {
        return false;
    }

    for (const SkinBone& Follower : GetSkinBones())
    {
        if (!Bytes.ContainsText(Follower.m_Name.Get()) || Follower.m_Bone >= static_cast<int64_t>(m_BoneCount))
        {
            return false;
        }
    }

    for (const Bone& Node : GetBones())
    {
        if (!Bytes.ContainsText(Node.m_Name.Get()) || Node.m_Parent < kNoParent || Node.m_Parent >= static_cast<int64_t>(m_BoneCount))
        {
            return false;
        }
    }

    for (const MaterialSlot& Slot : GetMaterials())
    {
        if (!Bytes.ContainsText(Slot.m_Name.Get()))
        {
            return false;
        }
    }

    for (const Shape& Part : GetShapes())
    {
        const bool IsSizeKnown = Part.m_IndexSize == sizeof(uint16_t) || Part.m_IndexSize == sizeof(uint32_t);

        if (!Bytes.ContainsArray(Part.m_Streams.Get(), Part.m_StreamCount) || !IsSizeKnown ||
            !IsInside(Part.m_IndexOffset, Part.m_IndexCount, Part.m_IndexSize, m_IndexDataSize))
        {
            return false;
        }

        for (const Stream& Attribute : GetStreams(Part))
        {
            if (!IsInside(Attribute.m_Offset, Part.m_VertexCount, Attribute.m_Stride, m_VertexDataSize))
            {
                return false;
            }
        }
    }

    for (const SubMesh& Part : GetSubMeshes())
    {
        if (Part.m_Shape >= m_ShapeCount || Part.m_Material >= m_MaterialCount ||
            !IsInside(Part.m_FirstIndex, Part.m_IndexCount, 1, GetShapes()[Part.m_Shape].m_IndexCount))
        {
            return false;
        }
    }

    return true;
}

template <typename T>
static bool AreIndicesBelow(const uint8_t* First, uint32_t Count, uint32_t Limit) noexcept
{
    for (uint32_t Position = 0; Position < Count; ++Position)
    {
        T Index = 0;
        memcpy(&Index, First + size_t{ Position } * sizeof(T), sizeof(T));

        if (Index >= Limit)
        {
            return false;
        }
    }

    return true;
}

bool tpGxMeshHead::FitsData(std::span<const uint8_t> Data) const noexcept
{
    if (!IsInside(GetVertexDataOffset(), m_VertexDataSize, 1, Data.size()) ||
        !IsInside(GetIndexDataOffset(), m_IndexDataSize, 1, Data.size()))
    {
        return false;
    }

    for (const Shape& Part : GetShapes())
    {
        const uint8_t* First = Data.data() + GetIndexDataOffset() + Part.m_IndexOffset;
        const bool IsRight = Part.m_IndexSize == sizeof(uint16_t)
                                 ? AreIndicesBelow<uint16_t>(First, Part.m_IndexCount, Part.m_VertexCount)
                                 : AreIndicesBelow<uint32_t>(First, Part.m_IndexCount, Part.m_VertexCount);

        if (!IsRight)
        {
            return false;
        }
    }

    return true;
}

} // namespace tp::gx
