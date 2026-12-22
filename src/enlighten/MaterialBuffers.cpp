#include "enlighten/MaterialBuffers.h"

#include <cstring>

#include "enlighten/DirectInputLighting.h"

namespace Enlighten
{

static constexpr float kByteMax = 255.0f;
static constexpr float kByteScale = 1.0f / kByteMax;

// ---- the buffers ---------------------------------------------------------------------------------------------------

template <typename T>
uint32_t ClusterBuffer<T>::GetSize(const InputWorkspace* Workspace) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Workspace);

    return Header != nullptr ? static_cast<uint32_t>(sizeof(ClusterBuffer) + sizeof(T) * static_cast<size_t>(Header->m_ClusterCount))
                             : UINT32_MAX;
}

template <typename T>
ClusterBuffer<T>* ClusterBuffer<T>::Create(const InputWorkspace* Workspace, void* Memory) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Workspace);

    if (Header == nullptr || Memory == nullptr)
    {
        return nullptr;
    }

    auto* Buffer = static_cast<ClusterBuffer*>(Memory);
    Buffer->m_SystemId = Workspace->m_SystemId;
    Buffer->m_ClusterCount = Header->m_ClusterCount;
    Buffer->m_DataOffset = static_cast<int32_t>(sizeof(ClusterBuffer));
    Buffer->m_Unknown18 = 0;
    Buffer->m_Unknown1C = 0;
    memset(Buffer->GetValues(), 0, sizeof(T) * static_cast<size_t>(Header->m_ClusterCount));

    return Buffer;
}

template struct ClusterBuffer<PackedColour>;
template struct ClusterBuffer<HalfColour>;

// ---- colours -------------------------------------------------------------------------------------------------------

static Float4 MaskW(void) noexcept
{
    return LaneMask(false, false, false, true);
}

Float4 PackedColour::Unpack(void) const noexcept
{
    const Float4 Colour = Float4(static_cast<float>(m_Red), static_cast<float>(m_Green), static_cast<float>(m_Blue),
                                 static_cast<float>(m_Alpha)) *
                          Float4::Splat(kByteScale);

    return Select(MaskW(), Colour, Colour * Colour);
}

PackedColour PackedColour::Pack(Float4 Colour) noexcept
{
    const Float4 Positive = Max(Colour, Float4::Zero());
    const Float4 Rooted = Select(MaskW(), Positive, SquareRoot(Positive));
    const Float4 Rounded = Min(Rooted * Float4::Splat(kByteMax) + Float4::Splat(0.5f), Float4::Splat(kByteMax));
    const __m128i Whole = _mm_cvttps_epi32(Rounded);

    alignas(16) int32_t Bytes[4];
    _mm_store_si128(reinterpret_cast<__m128i*>(Bytes), Whole);

    return { static_cast<uint8_t>(Bytes[0]), static_cast<uint8_t>(Bytes[1]), static_cast<uint8_t>(Bytes[2]),
             static_cast<uint8_t>(Bytes[3]) };
}

// ---- from a picture ------------------------------------------------------------------------------------------------

static const PackedColour& GetTexel(const TextureParams& Texture, ClusterMaterialsHeader::Texel Place) noexcept
{
    const int32_t Index = Place.m_X + Place.m_Y * Texture.m_RowPitch / static_cast<int32_t>(sizeof(PackedColour));

    return reinterpret_cast<const PackedColour*>(Texture.m_Pixels)[Index];
}

/** @brief Calls Store with every cluster and the mean of what GetColour says of its samples. */
template <typename GetColourOf, typename StoreValue>
static bool AverageOverClusters(const ClusterAlbedoWorkspaceMaterialData& Materials, GetColourOf GetColour, StoreValue Store) noexcept
{
    const auto* Header = Materials.m_ClusterMaterials.Get<ClusterMaterialsHeader>();

    if (Header == nullptr || Materials.m_ClusterMaterials.m_Type != RadDataType::ClusterMaterials)
    {
        return false;
    }

    if (Header->m_SampleCount == 0)
    {
        return true;
    }

    const auto* Bytes = reinterpret_cast<const uint8_t*>(Header);
    const auto* Counts = reinterpret_cast<const uint16_t*>(Bytes + Header->m_CountOffset);
    const auto* Part = reinterpret_cast<const ClusterMaterialsHeader::Part*>(Bytes + Header->m_PartOffset);
    const auto* Texels = reinterpret_cast<const ClusterMaterialsHeader::Texel*>(Bytes + Header->m_TexelOffset);
    const auto* Weights = reinterpret_cast<const uint16_t*>(Bytes + Header->m_WeightOffset);
    size_t Sample = 0;

    for (uint32_t Cluster = 0; Cluster < Header->m_ClusterCount; ++Cluster)
    {
        Float4 Sum = Float4::Zero();
        int32_t Total = 0;

        for (uint32_t Index = 0; Index < Counts[Cluster]; ++Index, ++Part)
        {
            Float4 PartSum = Float4::Zero();

            for (int32_t Weight = 0; Weight < Part->m_Weight; ++Sample)
            {
                PartSum = PartSum + GetColour(Texels[Sample]) * Float4::Splat(static_cast<float>(Weights[Sample]));
                Weight += Weights[Sample];
            }

            Sum = Sum + PartSum;
            Total += Part->m_Weight;
        }

        Store(Cluster, Total != 0 ? Sum * Float4::Splat(1.0f / static_cast<float>(Total)) : Float4::Zero());
    }

    return true;
}

bool InitialiseAlbedoBufferFromTexture(const ClusterAlbedoWorkspaceMaterialData& Materials, const TextureParams& Texture,
                                       AlbedoBuffer& Albedo) noexcept
{
    const auto GetColour = [&Texture](ClusterMaterialsHeader::Texel Place) { return GetTexel(Texture, Place).Unpack(); };
    const auto Store = [&Albedo](uint32_t Cluster, Float4 Mean) { Albedo.GetValues()[Cluster] = PackedColour::Pack(Mean); };

    return AverageOverClusters(Materials, GetColour, Store);
}

bool InitialiseEmissiveBufferFromTexture(const ClusterAlbedoWorkspaceMaterialData& Materials, const TextureParams& Texture,
                                         float FixedPointMaximum, EmissiveBuffer& Emissive) noexcept
{
    static constexpr float kLargestHalf = 65504.0f;

    if (!(FixedPointMaximum > 0.0f))
    {
        return false;
    }

    const float Brightest = 1.0f / (1.0f / FixedPointMaximum);

    const auto GetColour = [&Texture, Brightest](ClusterMaterialsHeader::Texel Place)
    {
        const PackedColour& Texel = GetTexel(Texture, Place);
        const Float4 Colour(static_cast<float>(Texel.m_Red) * kByteScale, static_cast<float>(Texel.m_Green) * kByteScale,
                            static_cast<float>(Texel.m_Blue) * kByteScale, 0.0f);
        const float Brightness = static_cast<float>(Texel.m_Alpha) * Brightest * kByteScale;

        return Select(MaskW(), Float4::Splat(1.0f), Colour * Float4::Splat(Brightness));
    };

    const auto Store = [&Emissive](uint32_t Cluster, Float4 Mean)
    {
        const Float4 Inside = Max(Min(Mean, Float4::Splat(kLargestHalf)), Float4::Zero());
        _mm_storel_epi64(reinterpret_cast<__m128i*>(Emissive.GetValues() + Cluster), PackHalf4(Inside));
    };

    return AverageOverClusters(Materials, GetColour, Store);
}

} // namespace Enlighten
