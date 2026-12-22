#include "enlighten/IrradianceSolver.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>

#include "capgras/Log.h"
#include "enlighten/GeoHash.h"
#include "enlighten/LightList.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

static constexpr size_t kClustersAtOnce = 16;
static constexpr size_t kLaneCount = 4;
static constexpr float kByteScale = 1.0f / 255.0f;

// ---- the directions ------------------------------------------------------------------------------------------------

/**
 * @brief The 256 directions that a byte can stand for: none at all, and 255 points spread evenly over the unit sphere, a Hammersley set.
 * Retail has them as a table (0x140CCA960) whose numbers were written down with six decimals; worked out like this, all are the same to
 * the last bit (measured).
 */
class DirectionTable
{
public:
    static constexpr size_t kCount = 256;

    DirectionTable(void) noexcept
    {
        static constexpr size_t kPointCount = kCount - 1;
        static constexpr int kIndexBits = 8;

        m_Directions[0] = Float4(0.0f, 0.0f, 0.0f, 1.0f);

        for (size_t Point = 0; Point < kPointCount; ++Point)
        {
            uint32_t Mirrored = 0; // the bits of the index the other way around

            for (int Bit = 0; Bit < kIndexBits; ++Bit)
            {
                Mirrored |= (static_cast<uint32_t>(Point) >> Bit & 1) << (kIndexBits - 1 - Bit);
            }

            const float Z = 2.0f * static_cast<float>(Mirrored) / static_cast<float>(kCount) - 1.0f;
            const float Radius = sqrtf(1.0f - Z * Z);
            const float Angle = 2.0f * std::numbers::pi_v<float> * ((static_cast<float>(Point) + 0.5f) / static_cast<float>(kPointCount));
            const float X = Radius * static_cast<float>(cos(static_cast<double>(Angle)));
            const float Y = Radius * static_cast<float>(sin(static_cast<double>(Angle)));

            m_Directions[Point + 1] = Float4(Round(X), Round(Y), Round(Z), 1.0f);
        }
    }

    Float4 operator[](size_t Index) const noexcept { return m_Directions[Index]; }

private:
    static float Round(float Value) noexcept
    {
        static constexpr double kDecimals = 1.0e6;

        return static_cast<float>(std::round(static_cast<double>(Value) * kDecimals) / kDecimals);
    }

    std::array<Float4, kCount> m_Directions;
};

static const DirectionTable s_Directions;

// ---- the light of the clusters -------------------------------------------------------------------------------------

/** @brief Four clusters: a colour each, times how much it counts, and how bright it is. */
struct FourClusters
{
    Points4 m_Colours;
    Float4 m_Luminance;

    static FourClusters Make(Float4 First, Float4 Second, Float4 Third, Float4 Fourth) noexcept
    {
        static constexpr float kRed = 0.2126f; // Rec. 709
        static constexpr float kGreen = 0.7152f;
        static constexpr float kBlue = 0.0722f;
        const Points4 Colours = Points4::Transpose(First, Second, Third, Fourth);

        return { Colours, Dot(Colours, { Float4::Splat(kRed), Float4::Splat(kGreen), Float4::Splat(kBlue) }) };
    }
};

/** @brief Sixteen clusters in the order that their weights are unpacked in: 0 2 4 6, 1 3 5 7, 8 10 12 14, 9 11 13 15. */
using ClusterBlock = std::array<FourClusters, 4>;

/** @brief The first cluster of a part of a block; the other three are every second one from there. */
static constexpr size_t GetFirstOfPart(size_t Part) noexcept
{
    return Part / 2 * (2 * kLaneCount) + Part % 2;
}

static size_t GetBlockCount(const RadiosityHeader::PixelGroup& Group) noexcept
{
    return (Group.m_ClusterCount + kClustersAtOnce - 1) / kClustersAtOnce;
}

/** @brief Takes light one cluster at a time and lays it out in blocks. */
class BlockWriter
{
public:
    explicit BlockWriter(ClusterBlock* Blocks) noexcept : m_Blocks(Blocks) {}

    size_t GetCount(void) const noexcept { return m_Count; }

    void Add(Float4 Light) noexcept
    {
        m_Waiting[m_Count % kClustersAtOnce] = Light;
        ++m_Count;

        if (m_Count % kClustersAtOnce == 0)
        {
            ClusterBlock& Block = m_Blocks[m_Count / kClustersAtOnce - 1];

            for (size_t Part = 0; Part < Block.size(); ++Part)
            {
                const Float4* First = m_Waiting + GetFirstOfPart(Part);
                Block[Part] = FourClusters::Make(First[0], First[2], First[4], First[6]);
            }
        }
    }

    /** @brief Fills the last block up with darkness. */
    void Finish(void) noexcept
    {
        while (m_Count % kClustersAtOnce != 0)
        {
            Add(Float4::Zero());
        }
    }

private:
    ClusterBlock* m_Blocks;
    size_t m_Count = 0;
    Float4 m_Waiting[kClustersAtOnce];
};

/**
 * @brief Collects the light of a group's clusters.
 * @return the sum of it; in the fourth lane, how much of it is new since the last solve.
 */
static Float4 GatherClusters(const RadiosityHeader::PixelGroup& Group, const RadiosityHeader::GroupLists& Lists,
                             const InputLightingBuffer* const* Inputs, ClusterBlock* Blocks) noexcept
{
    static constexpr float kLargestRoot = 15.0f; // of a pixel's weight
    static constexpr float kLargestScale = 65535.0f;
    static constexpr float kWeightScale = 1.0f / (kLargestRoot * kLargestRoot * kLargestScale);
    BlockWriter Writer(Blocks);
    Float4 Total = Float4::Zero();

    for (size_t System = 0; System < Group.m_SystemCount; ++System)
    {
        const InputLightingBuffer* Input = Inputs[System];
        const size_t End = Writer.GetCount() + Lists.m_ClustersOfSystem[System];
        Float4 Sum = Float4::Zero();

        for (size_t Cluster = Writer.GetCount(); Cluster < End; ++Cluster)
        {
            if (Input == nullptr)
            {
                Writer.Add(Float4::Zero());
                continue;
            }

            const float Scale = static_cast<float>(Lists.m_ClusterScales[Cluster]) * kWeightScale;
            const Float4 Light = Float4::Splat(Scale) * LoadLightValue(Input->GetValues(), Lists.m_Clusters[Cluster], Input->m_Precision);
            Writer.Add(Light);
            Sum = Sum + Light;
        }

        if (Input != nullptr)
        {
            Total = Total + (Input->m_Unknown18 != 0 ? KeepXyz(Sum) : Sum);
        }
    }

    Writer.Finish();

    return Total;
}

// ---- one pixel -----------------------------------------------------------------------------------------------------

/** @brief The weights of sixteen clusters, from the eight bytes that hold their roots. */
struct UnpackedWeights
{
    Float4 m_Parts[4]; // in the order of a ClusterBlock

    explicit UnpackedWeights(const uint8_t* Packed) noexcept
    {
        static constexpr int kBitsPerRoot = 4;
        static constexpr int16_t kRootMask = 0x0F;
        const __m128i Zero = _mm_setzero_si128();
        const __m128i Bytes = _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(Packed)), Zero);
        const __m128i EvenRoots = _mm_and_si128(Bytes, _mm_set1_epi16(kRootMask));
        const __m128i OddRoots = _mm_srli_epi16(Bytes, kBitsPerRoot);
        const __m128i Even = _mm_mullo_epi16(EvenRoots, EvenRoots);
        const __m128i Odd = _mm_mullo_epi16(OddRoots, OddRoots);

        m_Parts[0] = _mm_cvtepi32_ps(_mm_unpacklo_epi16(Even, Zero));
        m_Parts[1] = _mm_cvtepi32_ps(_mm_unpacklo_epi16(Odd, Zero));
        m_Parts[2] = _mm_cvtepi32_ps(_mm_unpackhi_epi16(Even, Zero));
        m_Parts[3] = _mm_cvtepi32_ps(_mm_unpackhi_epi16(Odd, Zero));
    }
};

/** @brief The light on one pixel. */
static Float4 SolvePixel(std::span<const ClusterBlock> Blocks, const uint8_t* Weights, Float4 Scale) noexcept
{
    Points4 Sum = Points4::Splat(Float4::Zero());

    for (const ClusterBlock& Block : Blocks)
    {
        const UnpackedWeights Unpacked(Weights);
        Weights += kClustersAtOnce / 2;

        for (size_t Part = 0; Part < Block.size(); ++Part)
        {
            const Points4 Light = Block[Part].m_Colours * Unpacked.m_Parts[Part];
            Sum = { Sum.m_X + Light.m_X, Sum.m_Y + Light.m_Y, Sum.m_Z + Light.m_Z };
        }
    }

    const Float4 RedAndGreen = Select(LaneMask(true, false, false, false), SumLanes(Sum.m_X), SumLanes(Sum.m_Y));
    const Float4 Colour = Select(LaneMask(true, true, false, false), RedAndGreen, SumLanes(Sum.m_Z));

    return Max(Float4::Zero(), KeepXyz(Colour)) * Scale;
}

/**
 * @brief The mean of the directions that a pixel's light comes from, by how bright it is. All of it goes from 0 to 1, like a colour.
 * @param Directions a byte for each cluster.
 */
static Float4 SolveDirection(std::span<const ClusterBlock> Blocks, const uint8_t* Weights, const uint8_t* Directions,
                             const uint8_t (&PackedNormal)[4], bool bWithRebalancing) noexcept
{
    static constexpr float kLeastLight = 0.001f;
    const Float4 Half = Float4::Splat(0.5f);
    Float4 Sum = Float4::Zero();

    for (const ClusterBlock& Block : Blocks)
    {
        const UnpackedWeights Unpacked(Weights);

        for (size_t Part = 0; Part < Block.size(); ++Part)
        {
            const Float4 Light = Block[Part].m_Luminance * Unpacked.m_Parts[Part];
            const uint8_t* First = Directions + GetFirstOfPart(Part);

            Sum = Sum + s_Directions[First[0]] * Light.Splat<0>();
            Sum = Sum + s_Directions[First[2]] * Light.Splat<1>();
            Sum = Sum + s_Directions[First[4]] * Light.Splat<2>();
            Sum = Sum + s_Directions[First[6]] * Light.Splat<3>();
        }

        Weights += kClustersAtOnce / 2;
        Directions += kClustersAtOnce;
    }

    const float Total = Sum.Splat<3>().GetX();
    const Float4 Mean = Sum * Float4::Splat(1.0f / (Total > kLeastLight ? Total : kLeastLight));
    const Float4 Bytes(static_cast<float>(PackedNormal[0]), static_cast<float>(PackedNormal[1]), static_cast<float>(PackedNormal[2]),
                       static_cast<float>(PackedNormal[3]));
    const Float4 Normal = KeepXyz(Bytes * Float4::Splat(2.0f * kByteScale) - Float4::Splat(1.0f));
    const float Facing = (SumLanes(Normal * Mean).GetX() + 1.0f) * 0.5f;
    const float Least = bWithRebalancing ? 0.5f : 1.0f;

    return Select(MaskXyz(), Mean * Half + Half, Float4::Splat(Facing > Least ? Facing : Least));
}

// ---- the directions as a texture -----------------------------------------------------------------------------------

/** @brief What is known about a square of 2 by 2 pixels. The numbers are retail's. */
enum class QuadState : uint8_t
{
    New = 0,
    Kept = 1,       // its light has not changed: the texture stays as it is
    Unknown = 0xFF, // no group has it
};

/** @brief The direction of a square whose light has not changed, from the texture: the mean of its four pixels. */
static Float4 ReadDirection(const PackedColour* TopLeft, int32_t Pitch) noexcept
{
    const auto Load = [](const PackedColour& Pixel)
    {
        int32_t Bits;
        memcpy(&Bits, &Pixel, sizeof(Bits));

        return _mm_cvtsi32_si128(Bits);
    };

    const __m128i Zero = _mm_setzero_si128();
    const __m128i Left = _mm_avg_epu8(Load(TopLeft[0]), Load(TopLeft[Pitch]));
    const __m128i Right = _mm_avg_epu8(Load(TopLeft[1]), Load(TopLeft[Pitch + 1]));
    const __m128i Mean = _mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_avg_epu8(Left, Right), Zero), Zero);

    return Float4(_mm_cvtepi32_ps(Mean)) * Float4::Splat(kByteScale);
}

static PackedColour PackDirection(Float4 Value) noexcept
{
    static constexpr float kByteMax = 255.0f;
    const Float4 Scaled = Max(Float4::Zero(), Min(Float4::Splat(1.0f), Value)) * Float4::Splat(kByteMax);
    alignas(16) int32_t Bytes[kLaneCount];
    _mm_store_si128(reinterpret_cast<__m128i*>(Bytes), _mm_cvttps_epi32(Scaled));

    return { static_cast<uint8_t>(Bytes[0]), static_cast<uint8_t>(Bytes[1]), static_cast<uint8_t>(Bytes[2]),
             static_cast<uint8_t>(Bytes[3]) };
}

/**
 * @brief Draws the directions, one for each square, into a texture of four times the size: every pixel is a mix of the four squares next
 * to it. Where a neighbour belongs to another surface, the values are carried on past the edge. 0x14072BC10 with 0x140724ED0 (read).
 */
static void FillDirections(const RadiosityHeader& Radiosity, const Float4* Quads, const QuadState* States, PackedColour* Texture,
                           int32_t Pitch) noexcept
{
    const Float4 Near = Float4::Splat(9.0f / 16.0f);
    const Float4 Side = Float4::Splat(3.0f / 16.0f);
    const Float4 Far = Float4::Splat(1.0f / 16.0f);
    const ptrdiff_t Width = Radiosity.GetQuadsPerRow();
    const std::span<const uint8_t> Neighbours = Radiosity.GetNeighbours();

    for (size_t Index = 0; Index < Neighbours.size(); ++Index)
    {
        if (States[Index] != QuadState::New)
        {
            continue;
        }

        const Float4* Quad = Quads + Index;
        const Float4 Middle = *Quad;

        const auto Take = [Quad, Known = Neighbours[Index]](DirectionNeighbour Where, ptrdiff_t Offset, Float4 Otherwise)
        { return (Known & Where) != 0 ? Quad[Offset] : Otherwise; };

        const Float4 Left = Take(DirectionNeighbour_Left, -1, Middle);
        const Float4 Right = Take(DirectionNeighbour_Right, 1, Middle);
        const Float4 Up = Take(DirectionNeighbour_Up, -Width, Middle);
        const Float4 Down = Take(DirectionNeighbour_Down, Width, Middle);
        const Float4 UpLeft = Take(DirectionNeighbour_UpLeft, -Width - 1, Up + Left - Middle);
        const Float4 DownLeft = Take(DirectionNeighbour_DownLeft, Width - 1, Down + Left - Middle);
        const Float4 UpRight = Take(DirectionNeighbour_UpRight, -Width + 1, Up + Right - Middle);
        const Float4 DownRight = Take(DirectionNeighbour_DownRight, Width + 1, Down + Right - Middle);

        const Float4 LeftPart = Left * Side + Middle * Near;
        const Float4 RightPart = Right * Side + Middle * Near;
        const size_t Column = Index % static_cast<size_t>(Width);
        const size_t Row = Index / static_cast<size_t>(Width);
        PackedColour* Pixels = Texture + 2 * (Row * static_cast<size_t>(Pitch) + Column);

        Pixels[0] = PackDirection(Up * Side + LeftPart + UpLeft * Far);
        Pixels[Pitch] = PackDirection(Down * Side + LeftPart + DownLeft * Far);
        Pixels[1] = PackDirection(RightPart + Up * Side + UpRight * Far);
        Pixels[Pitch + 1] = PackDirection(RightPart + Down * Side + DownRight * Far);
    }
}

// ---- the whole lightmap --------------------------------------------------------------------------------------------

/** @brief Denormal numbers count as 0 while this lives, as in retail's solvers (0x140762B40, read). */
class DenormalsAreZero
{
public:
    DenormalsAreZero(void) noexcept : m_Before(_mm_getcsr())
    {
        static constexpr uint32_t kFlushResults = 0x8000;
        static constexpr uint32_t kFlushOperands = 0x0040;

        _mm_setcsr(m_Before | kFlushResults | kFlushOperands);
    }

    ~DenormalsAreZero(void) { _mm_setcsr(m_Before); }

    DenormalsAreZero(const DenormalsAreZero&) = delete;
    DenormalsAreZero& operator=(const DenormalsAreZero&) = delete;

private:
    uint32_t m_Before;
};

/**
 * @brief Pairs the systems that the data names with their light. A system that is not loaded, or whose light has another size, is black.
 * 0x14075E820 with 0x140762FD0 (read). So is the last one of every list, which is no system: it makes the clusters of a group an even
 * number, and has no number of its own for the one it adds. The game never has light for it.
 * @return null, or what is wrong.
 */
static const char* FindInputs(const RadiosityHeader& Radiosity, const IrradianceTask& Task, const InputLightingBuffer** Inputs) noexcept
{
    const auto Systems = Radiosity.GetSystems();
    const auto Sizes = Radiosity.GetInputSizes();

    for (size_t Index = 0; Index < Systems.size(); ++Index)
    {
        const bool bIsSky = Systems[Index] == Geo::kEnvironmentGuid;
        const InputLightingBuffer* Input = bIsSky ? Task.m_Environment : Task.m_InputLighting[Index];
        Inputs[Index] = Systems[Index] != Geo::kInvalidGuid ? Input : nullptr;

        if (Inputs[Index] == nullptr)
        {
            continue;
        }

        if (Input->m_SystemId != Systems[Index])
        {
            return "the input lighting is of other systems, or in another order";
        }

        if (Input->GetValueCount() != static_cast<size_t>(Sizes[Index]) + 1)
        {
            Inputs[Index] = nullptr;

            if (bIsSky)
            {
                return "the light of the sky has another size than the data was made for";
            }
        }
    }

    return nullptr;
}

/** @brief Whether the history is of these systems and this scale; it is brought up to date. 0x14075FFB0 and in 0x140751FA0 (read). */
static bool DoesHistoryHold(const RadiosityHeader& Radiosity, const InputLightingBuffer* const* Inputs, float Scale,
                            std::span<float> History) noexcept
{
    static constexpr uint32_t kSeed = 0xFAFAFAFA;
    static constexpr float kLeastDifference = 1.1920929e-07f; // FLT_EPSILON
    static constexpr size_t kWordsPerGuid = sizeof(Geo::GeoGuid) / sizeof(uint32_t);
    float& StoredHash = History[static_cast<size_t>(Radiosity.m_GroupCount)];
    float& StoredScale = History[static_cast<size_t>(Radiosity.m_GroupCount) + 1];
    uint32_t Hash = kSeed;

    for (int32_t Index = 0; Index < Radiosity.m_SystemCount; ++Index)
    {
        const Geo::GeoGuid Id = Inputs[Index] != nullptr ? Inputs[Index]->m_SystemId : Geo::GeoGuid{};
        Hash = Geo::HashWords(&Id, kWordsPerGuid, Hash);
    }

    const bool bIsSameHash = memcmp(&StoredHash, &Hash, sizeof(Hash)) == 0; // as bits: some of them are no number
    const bool bIsSameScale = !(fabsf(Scale - StoredScale) > kLeastDifference);

    if (!bIsSameHash)
    {
        memcpy(&StoredHash, &Hash, sizeof(Hash));
    }

    if (!bIsSameScale)
    {
        StoredScale = Scale;
    }

    return bIsSameHash && bIsSameScale;
}

/** @brief Adds up what has changed on a group, and says whether that is enough to solve it again. */
static bool HasChangedEnough(Float4 GroupLight, float& Changed, float Threshold, float LeastLight) noexcept
{
    static constexpr float kThird = 1.0f / 3.0f;
    static constexpr float kSolved = -1.0f;

    if (Threshold > 0.0f)
    {
        const float Before = Changed > 0.0f ? Changed : 0.0f;
        const float Light = Dot4(KeepXyz(Float4::Splat(kThird)), GroupLight).GetX();
        Changed = GroupLight.Splat<3>().GetX() + Before;

        if (!(Changed / (Light + LeastLight) >= Threshold))
        {
            return false;
        }
    }

    Changed = kSolved;

    return true;
}

static const RadiosityHeader* GetRadiosity(const RadSystemCore& CoreSystem) noexcept
{
    const auto* Radiosity = CoreSystem.m_RadiosityPrecomp.Get<RadiosityHeader>();

    return Radiosity != nullptr && Radiosity->m_Signature == kRadiositySignature ? Radiosity : nullptr;
}

/** @brief The largest of a group. */
static size_t GetMostBlocks(const RadiosityHeader& Radiosity) noexcept
{
    size_t Most = 0;

    for (const RadiosityHeader::PixelGroup& Group : Radiosity.GetGroups())
    {
        Most = std::max(Most, GetBlockCount(Group));
    }

    return Most;
}

size_t GetIrradianceScratchSize(const RadSystemCore& CoreSystem) noexcept
{
    const RadiosityHeader* Radiosity = GetRadiosity(CoreSystem);

    if (Radiosity == nullptr)
    {
        return 0;
    }

    const size_t QuadCount = Radiosity->GetNeighbours().size();

    return ScratchMemory::GetSize<const InputLightingBuffer*>(static_cast<size_t>(Radiosity->m_SystemCount)) +
           ScratchMemory::GetSize<QuadState>(QuadCount) + ScratchMemory::GetSize<Float4>(QuadCount) +
           ScratchMemory::GetSize<ClusterBlock>(GetMostBlocks(*Radiosity));
}

const char* SolveIrradiance(const IrradianceTask& Task, std::span<uint8_t> Scratch, uint32_t& SolvedPixels) noexcept
{
    static constexpr float kSolveAll = -1.0f;
    static constexpr float kLeastLightScale = 1.0f / 127.0f;
    const RadiosityHeader* Radiosity = Task.m_CoreSystem != nullptr ? GetRadiosity(*Task.m_CoreSystem) : nullptr;
    SolvedPixels = 0;

    if (Radiosity == nullptr || Task.m_Irradiance == nullptr || Task.m_Directions == nullptr ||
        Task.m_InputLighting.size() < static_cast<size_t>(Radiosity->m_SystemCount) ||
        Task.m_History.m_Values.size() < SolverHistory::GetCount(*Radiosity))
    {
        return "a part of the task is missing";
    }

    const DenormalsAreZero FloatingPointMode;
    const size_t QuadCount = Radiosity->GetNeighbours().size();
    ScratchMemory Memory(Scratch);
    auto* Inputs = Memory.Take<const InputLightingBuffer*>(static_cast<size_t>(Radiosity->m_SystemCount));
    auto* States = Memory.Take<QuadState>(QuadCount);
    auto* Quads = Memory.Take<Float4>(QuadCount);
    auto* AllBlocks = Memory.Take<ClusterBlock>(GetMostBlocks(*Radiosity));

    if (Inputs == nullptr || States == nullptr || Quads == nullptr || AllBlocks == nullptr)
    {
        return "too little scratch memory";
    }

    if (const char* Fault = FindInputs(*Radiosity, Task, Inputs); Fault != nullptr)
    {
        return Fault;
    }

    const Float4 OutputScale = Float4::Splat(Task.m_OutputScale);
    const float LeastLight = Task.m_LeastLight * kLeastLightScale;
    const bool bHistoryHolds = DoesHistoryHold(*Radiosity, Inputs, Task.m_OutputScale, Task.m_History.m_Values);
    const float Threshold = bHistoryHolds ? Task.m_CoherenceThreshold : kSolveAll;
    size_t GroupIndex = 0;

    std::fill_n(States, QuadCount, QuadState::Unknown);

    for (const RadiosityHeader::PixelGroup& Group : Radiosity->GetGroups())
    {
        const RadiosityHeader::GroupLists Lists = Group.GetLists();
        const Float4 GroupLight = GatherClusters(Group, Lists, Inputs, AllBlocks);
        const std::span<const ClusterBlock> Blocks(AllBlocks, GetBlockCount(Group));
        const bool bIsNew = HasChangedEnough(GroupLight, Task.m_History.m_Values[GroupIndex++], Threshold, LeastLight);

        for (size_t Quad = 0; Quad < Group.m_QuadCount; ++Quad) // these are the first pixels, one in each square
        {
            const size_t Column = Lists.m_PixelX[Quad] / 2u;
            const size_t Row = Lists.m_PixelY[Quad] / 2u;
            const size_t Place = Row * Radiosity->GetQuadsPerRow() + Column;
            const uint8_t* Weights = Lists.m_Weights + Quad * (Group.m_ClusterCount / 2);
            const uint8_t* Directions = Lists.m_Directions + Quad * Group.m_ClusterCount;
            const PackedColour* Before = Task.m_Directions + 2 * (Row * static_cast<size_t>(Task.m_DirectionPitch) + Column);

            Quads[Place] = bIsNew ? SolveDirection(Blocks, Weights, Directions, Lists.m_Normals[Quad], Task.m_bWithRebalancing)
                                  : ReadDirection(Before, Task.m_DirectionPitch);
            States[Place] = bIsNew ? QuadState::New : QuadState::Kept;
        }

        if (!bIsNew)
        {
            continue;
        }

        for (size_t Pixel = 0; Pixel < Group.m_PixelCount; ++Pixel)
        {
            const Float4 Light = SolvePixel(Blocks, Lists.m_Weights + Pixel * (Group.m_ClusterCount / 2), OutputScale);
            const size_t Place = Lists.m_PixelY[Pixel] * static_cast<size_t>(Task.m_IrradiancePitch) + Lists.m_PixelX[Pixel];
            _mm_storel_epi64(reinterpret_cast<__m128i*>(Task.m_Irradiance + Place), PackHalf4(Light));
        }

        if (Group.m_CopiedPixelCount != 0)
        {
            capgras::NotBuilt(0x140754BF0, "lightmap pixels that are copies of others"); // no file has them (measured)
        }

        SolvedPixels += Group.m_PixelCount;
    }

    FillDirections(*Radiosity, Quads, States, Task.m_Directions, Task.m_DirectionPitch);

    return nullptr;
}

} // namespace Enlighten
