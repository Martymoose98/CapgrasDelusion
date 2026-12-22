#include "enlighten/DirectInputLighting.h"

#include <algorithm>
#include <cstring>

#include "enlighten/LightEvaluation.h"
#include "enlighten/LightList.h"

namespace Enlighten
{

static constexpr uint32_t kSamplesPerFour = 4;

// ---- the buffer ----------------------------------------------------------------------------------------------------

size_t GetLightValueSize(PrecisionHint Precision) noexcept
{
    static constexpr size_t kFullSize = 4 * sizeof(float);
    static constexpr size_t kHalfSize = 4 * sizeof(uint16_t);

    switch (Precision)
    {
    case PrecisionHint::Full: return kFullSize;
    case PrecisionHint::Half: return kHalfSize;
    default: return 0;
    }
}

void StoreLightValue(void* Values, size_t Index, PrecisionHint Precision, Float4 Value) noexcept
{
    uint8_t* Place = static_cast<uint8_t*>(Values) + Index * GetLightValueSize(Precision);

    if (Precision == PrecisionHint::Full)
    {
        _mm_store_ps(reinterpret_cast<float*>(Place), Value);
    }
    else if (Precision == PrecisionHint::Half)
    {
        _mm_storel_epi64(reinterpret_cast<__m128i*>(Place), PackHalf4(Value));
    }
}

Float4 LoadLightValue(const void* Values, size_t Index, PrecisionHint Precision) noexcept
{
    const uint8_t* Place = static_cast<const uint8_t*>(Values) + Index * GetLightValueSize(Precision);

    switch (Precision)
    {
    case PrecisionHint::Full: return Float4::Load(Place);
    case PrecisionHint::Half: return UnpackHalf4(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(Place)));
    default: return Float4::Zero();
    }
}

const InputWorkspaceHeader* GetInputWorkspaceHeader(const InputWorkspace* Workspace) noexcept
{
    const auto* Header = Workspace != nullptr ? Workspace->m_InputWorkspacePrecomp.Get<InputWorkspaceHeader>() : nullptr;
    const bool bIsUsable = Header != nullptr && Workspace->m_InputWorkspacePrecomp.m_Type == RadDataType::InputWorkspace &&
                           Header->m_Signature == kInputWorkspaceSignature;

    return bIsUsable ? Header : nullptr;
}

uint32_t IncidentLightingBuffer::GetSize(const InputWorkspace* Workspace, PrecisionHint Precision) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Workspace);

    if (Header == nullptr)
    {
        return UINT32_MAX;
    }

    const size_t ValueSize = GetLightValueSize(Precision) * static_cast<size_t>(Header->m_ClusterCount);

    return static_cast<uint32_t>(sizeof(IncidentLightingBuffer) + ValueSize);
}

IncidentLightingBuffer* IncidentLightingBuffer::Create(void* Memory, const InputWorkspace& Workspace, PrecisionHint Precision) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(&Workspace);

    if (Header == nullptr || Memory == nullptr)
    {
        return nullptr;
    }

    auto* Buffer = static_cast<IncidentLightingBuffer*>(Memory);
    Buffer->m_SystemId = Workspace.m_SystemId;
    Buffer->m_ClusterCount = Header->m_ClusterCount;
    Buffer->m_LastHash = 0;
    Buffer->m_Hash = 0;
    Buffer->m_Precision = Precision;
    memset(Buffer->GetValues(), 0, GetLightValueSize(Precision) * static_cast<size_t>(Header->m_ClusterCount));

    return Buffer;
}

uint32_t CalcLightVisibilitySize(const InputWorkspace& Workspace, InputLightType Type) noexcept
{
    static constexpr uint32_t kBitsPerByte = 8;
    static constexpr uint32_t kClusterAlignment = 32;
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(&Workspace);

    if (Header == nullptr)
    {
        return UINT32_MAX;
    }

    const auto AlignUp = [](uint32_t Value, uint32_t Alignment) { return (Value + Alignment - 1) / Alignment * Alignment; };

    switch (Type)
    {
    case InputLightType::Directional: return AlignUp(static_cast<uint32_t>(Header->m_ClusterCount), kClusterAlignment);
    case InputLightType::Rectangle: return 0;
    default:
        return AlignUp((static_cast<uint32_t>(Header->m_SampleCount) + kBitsPerByte - 1) / kBitsPerByte, sizeof(uint32_t));
    }
}

// ---- reading the workspace -----------------------------------------------------------------------------------------

/** @brief The parts of an input workspace that lighting reads. */
struct ClusterReader
{
    const __m128i* m_Samples;
    const InputWorkspaceHeader::Bounds* m_Clusters;
    const InputWorkspaceHeader::Bounds* m_Blocks;
    const uint32_t* m_Starts;

    explicit ClusterReader(const InputWorkspaceHeader& Header) noexcept
    {
        const auto* Bytes = reinterpret_cast<const uint8_t*>(&Header);
        m_Samples = reinterpret_cast<const __m128i*>(Bytes + Header.m_SampleOffset);
        m_Clusters = reinterpret_cast<const InputWorkspaceHeader::Bounds*>(Bytes + Header.m_ClusterOffset);
        m_Blocks = reinterpret_cast<const InputWorkspaceHeader::Bounds*>(Bytes + Header.m_BlockOffset);
        m_Starts = reinterpret_cast<const uint32_t*>(Bytes + Header.m_ClusterStartsOffset);
    }
};

/** @brief Turns 0 to 254 into 1 to -1: a stored normal points out of the surface, the ones that the lights are held against into it. */
static Float4 UnpackNormal(__m128i Lanes) noexcept
{
    static constexpr float kScale = -1.0f / 127.0f;

    return Float4(_mm_cvtepi32_ps(Lanes)) * Float4(kScale, kScale, kScale, 0.0f) + Float4(1.0f, 1.0f, 1.0f, 0.0f);
}

static SampleBounds ReadBounds(const InputWorkspaceHeader::Bounds& Bounds) noexcept
{
    const auto UnpackCorner = [](uint32_t Packed)
    {
        const __m128i Zero = _mm_setzero_si128();
        const __m128i Bytes = _mm_cvtsi32_si128(static_cast<int32_t>(Packed));

        return UnpackNormal(_mm_unpacklo_epi16(_mm_unpacklo_epi8(Bytes, Zero), Zero));
    };

    return { KeepXyz(Float4::Load(Bounds.m_Min)), KeepXyz(Float4::Load(Bounds.m_Max)), UnpackCorner(Bounds.m_FirstNormal),
             UnpackCorner(Bounds.m_LastNormal) };
}

/** @brief The normal that four samples share: the last byte of the first three. */
static Float4 ReadNormal(__m128i Four) noexcept
{
    static constexpr int kNormalShift = 24;
    const __m128i Lanes = _mm_and_si128(_mm_srli_epi32(Four, kNormalShift), _mm_castps_si128(MaskXyz()));

    return UnpackNormal(Lanes);
}

/** @brief The places of four samples, from bytes that go from one side of the cluster to the other. */
static Points4 ReadPositions(__m128i Four, const SampleBounds& Bounds) noexcept
{
    static constexpr float kByteScale = 1.0f / 255.0f;
    static constexpr int kByteBits = 8;
    const __m128i ByteMask = _mm_set1_epi32(0xFF);
    const Points4 Scale = Points4::Splat((Bounds.m_Max - Bounds.m_Min) * Float4::Splat(kByteScale));
    const Points4 Origin = Points4::Splat(Bounds.m_Min);

    const Float4 X = _mm_cvtepi32_ps(_mm_and_si128(Four, ByteMask));
    const Float4 Y = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(Four, kByteBits), ByteMask));
    const Float4 Z = _mm_cvtepi32_ps(_mm_and_si128(_mm_srli_epi32(Four, 2 * kByteBits), ByteMask));

    return { Scale.m_X * X + Origin.m_X, Scale.m_Y * Y + Origin.m_Y, Scale.m_Z * Z + Origin.m_Z };
}

// ---- one cluster ---------------------------------------------------------------------------------------------------

/** @brief A cluster and the lights that reach it. */
struct ClusterLighting
{
    const LightList& m_Lights;
    const ClusterReader& m_Reader;
    const SampleBounds& m_Bounds;
    uint32_t m_Cluster;
    uint32_t m_First; // four samples
    uint32_t m_End;

    /** @brief Directional light on the four samples from Index, which share a normal. */
    Float4 GetDirectional(uint32_t Index) const noexcept
    {
        const Points4 Normals = Points4::Splat(ReadNormal(m_Reader.m_Samples[Index]));

        return AddDirectionalLights(m_Lights, { {}, Normals, m_Cluster, Index }, Float4::Zero());
    }

    /** @brief The same for the normals of four times four samples at once. */
    Float4 GetDirectionalOfFourFours(uint32_t Index) const noexcept
    {
        const __m128i* Fours = m_Reader.m_Samples + Index;
        const Points4 Normals =
            Points4::Transpose(ReadNormal(Fours[0]), ReadNormal(Fours[1]), ReadNormal(Fours[2]), ReadNormal(Fours[3]));

        return AddDirectionalLights(m_Lights, { {}, Normals, m_Cluster, Index }, Float4::Zero());
    }

    /** @brief All kinds of light on four samples. */
    Float4 GetAll(uint32_t Index, bool bWithDirectional) const noexcept
    {
        const __m128i Four = m_Reader.m_Samples[Index];
        const SampleFour Samples{ ReadPositions(Four, m_Bounds), Points4::Splat(ReadNormal(Four)), m_Cluster, Index };

        Float4 Sum = AddBoxSpotlights(m_Lights, Samples, Float4::Zero());
        Sum = AddRectangleLights(m_Lights, Samples, Sum);
        Sum = bWithDirectional ? AddDirectionalLights(m_Lights, Samples, Sum) : Sum;
        Sum = AddPointLights(m_Lights, Samples, Sum);

        return AddSpotlights(m_Lights, Samples, Sum);
    }

    uint32_t GetCount(void) const noexcept { return m_End - m_First; }

    Float4 GetMean(Float4 Sum, uint32_t Count) const noexcept
    {
        return Sum * ReciprocalEstimate(Float4::Splat(static_cast<float>(std::max(Count, 1u))));
    }

    /** @brief Four fours at a time as long as there are as many, and then what is left. */
    template <typename Rest>
    Float4 SumDirectional(Rest GetRest) const noexcept
    {
        static constexpr uint32_t kFoursAtOnce = 4;
        Float4 Sum = Float4::Zero();
        uint32_t Index = m_First;

        for (; Index + kFoursAtOnce - 1 < m_End; Index += kFoursAtOnce)
        {
            Sum = Sum + GetDirectionalOfFourFours(Index);
        }

        Sum = Sum * Float4::Splat(static_cast<float>(kFoursAtOnce));

        for (; Index < m_End; ++Index)
        {
            Sum = Sum + GetRest(Index);
        }

        return Sum;
    }
};

/** @brief When no light at all has a place. */
static Float4 LightClusterByDirection(const ClusterLighting& Cluster, bool bHasOneNormal) noexcept
{
    if (bHasOneNormal)
    {
        return Cluster.GetDirectional(Cluster.m_First);
    }

    const Float4 Sum = Cluster.SumDirectional([&Cluster](uint32_t Index) { return Cluster.GetDirectional(Index); });

    return Cluster.GetMean(Sum, Cluster.GetCount());
}

/** @brief When the system also has lights with a place, though not all of its clusters need be in their reach. */
static Float4 LightCluster(const ClusterLighting& Cluster, bool bHasOneNormal) noexcept
{
    if (Cluster.m_Lights.IsDirectionalOnly())
    {
        if (bHasOneNormal)
        {
            return Cluster.GetMean(Float4::Zero() + Cluster.GetDirectional(Cluster.m_First), 1);
        }

        // Retail takes four fours here too, although only one is left: the normals of up to three fours of the next cluster count, and
        // behind the last cluster the bytes that follow the samples. Kept, for the same light; it never reads outside of the block,
        // because the bounds of the clusters follow, and those of at least one block.
        const Float4 Sum = Cluster.SumDirectional([&Cluster](uint32_t Index) { return Cluster.GetDirectionalOfFourFours(Index); });

        return Cluster.GetMean(Sum, Cluster.GetCount());
    }

    Float4 Sum = Float4::Zero();

    if (bHasOneNormal)
    {
        Sum = Sum + Float4::Splat(static_cast<float>(Cluster.GetCount())) * Cluster.GetDirectional(Cluster.m_First);
    }

    for (uint32_t Index = Cluster.m_First; Index < Cluster.m_End; ++Index)
    {
        Sum = Sum + Cluster.GetAll(Index, !bHasOneNormal);
    }

    return Cluster.GetMean(Sum, Cluster.GetCount());
}

// ---- the system ----------------------------------------------------------------------------------------------------

size_t GetDirectInputLightingScratchSize(std::span<const InputLightBase* const> Lights) noexcept
{
    return LightList::GetScratchSize(Lights);
}

bool DoDirectInputLighting(const DirectInputLightingParameters& Parameters, std::span<uint8_t> Scratch) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(Parameters.m_InputWorkspace);

    if (Header == nullptr || Parameters.m_LightingBuffer == nullptr)
    {
        return false;
    }

    IncidentLightingBuffer& Buffer = *Parameters.m_LightingBuffer;
    const uint32_t ClusterCount = static_cast<uint32_t>(Header->m_ClusterCount);
    const SampleBounds SystemBounds{ KeepXyz(Float4::Load(Header->m_BoxMin)), KeepXyz(Float4::Load(Header->m_BoxMax)), {}, {} };
    ScratchMemory Memory(Scratch);
    LightList All;
    LightList Lights;

    if (!All.Prepare(Parameters.m_Lights, Parameters.m_LightVisibility, Memory) || !Lights.PickForSystem(All, SystemBounds, Memory))
    {
        return false;
    }

    // Anything new?
    const uint32_t VisibilitySize = CalcLightVisibilitySize(*Parameters.m_InputWorkspace, InputLightType::Spotlight);
    const uint32_t Hash = Lights.IsEmpty() ? UINT32_MAX : Lights.GetHash(ClusterCount, VisibilitySize);

    if (Hash == Buffer.m_Hash && !Lights.HasAlwaysSolve())
    {
        Buffer.m_LastHash = Buffer.m_Hash;

        return true;
    }

    Buffer.m_Hash = Hash;

    const ClusterReader Reader(*Header);
    const auto Store = [&Buffer](uint32_t Cluster, Float4 Value)
    { StoreLightValue(Buffer.GetValues(), Cluster, Buffer.m_Precision, Value); };
    const auto GetCluster = [&Reader](const LightList& Reaching, const SampleBounds& Bounds, uint32_t Cluster) -> ClusterLighting
    { return { Reaching, Reader, Bounds, Cluster, Reader.m_Starts[Cluster], Reader.m_Starts[Cluster + 1] }; };

    if (Lights.IsEmpty() || Lights.IsDirectionalOnly())
    {
        const uint32_t BufferClusters = static_cast<uint32_t>(Buffer.m_ClusterCount);

        for (uint32_t Cluster = 0; Cluster < BufferClusters; ++Cluster)
        {
            const bool bHasOneNormal = Reader.m_Clusters[Cluster].HasOneNormal();
            Store(Cluster, Lights.IsEmpty() ? Float4::Zero()
                                            : LightClusterByDirection(GetCluster(Lights, SystemBounds, Cluster), bHasOneNormal));
        }

        return true;
    }

    // First the lights that reach 32 clusters, then of those the ones for each cluster.
    for (uint32_t First = 0; First < ClusterCount; First += InputWorkspaceHeader::kClustersPerBlock)
    {
        ScratchMemory BlockMemory = Memory;
        LightList BlockLights;

        if (!BlockLights.PickForBlock(Lights, ReadBounds(Reader.m_Blocks[First / InputWorkspaceHeader::kClustersPerBlock]), BlockMemory))
        {
            return false;
        }

        const uint32_t End = std::min(First + InputWorkspaceHeader::kClustersPerBlock, ClusterCount);

        for (uint32_t Cluster = First; Cluster < End; ++Cluster)
        {
            if (BlockLights.IsEmpty())
            {
                Store(Cluster, Float4::Zero());
                continue;
            }

            const SampleBounds Bounds = ReadBounds(Reader.m_Clusters[Cluster]);
            ScratchMemory ClusterMemory = BlockMemory;
            LightList ClusterLights;

            if (!ClusterLights.PickForCluster(BlockLights, Bounds, ClusterMemory))
            {
                return false;
            }

            const bool bHasOneNormal = Reader.m_Clusters[Cluster].HasOneNormal();
            Store(Cluster, ClusterLights.IsEmpty() ? Float4::Zero()
                                                   : LightCluster(GetCluster(ClusterLights, Bounds, Cluster), bHasOneNormal));
        }
    }

    return true;
}

} // namespace Enlighten
