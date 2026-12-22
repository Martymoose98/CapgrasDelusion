#include "enlighten/DirectionalVisibility.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "enlighten/DirectInputLighting.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

// ---- the unpacked blocks -------------------------------------------------------------------------------------------

PrecomputedVisibilityWorkspace::PrecomputedVisibilityWorkspace(const VisibilityHeader& Visibility, int32_t ClusterCount)
    : m_Visibility(&Visibility), m_PlaceSize(Visibility.GetPlaceSize(ClusterCount)),
      m_BlockSize(m_PlaceSize * static_cast<size_t>(Visibility.m_PlacesPerBlock)), m_Bytes(m_BlockSize * kSlotCount)
{
    m_BlockInSlot.fill(kEmpty);
}

std::array<const uint8_t*, PrecomputedVisibilityWorkspace::kSlotCount> PrecomputedVisibilityWorkspace::Find(
    const std::array<int32_t, kSlotCount>& Places) noexcept
{
    std::array<int32_t, kSlotCount> Blocks;
    std::ranges::transform(Places, Blocks.begin(), [this](int32_t Place) { return Place / m_Visibility->m_PlacesPerBlock; });

    std::array<const uint8_t*, kSlotCount> Found{};

    for (size_t Index = 0; Index < kSlotCount; ++Index)
    {
        auto Slot = std::ranges::find(m_BlockInSlot, Blocks[Index]);

        if (Slot == m_BlockInSlot.end())
        {
            // There are as many slots as blocks to find, so one of them holds nothing that is needed now.
            const auto IsFree = [&Blocks](int32_t Block) { return std::ranges::find(Blocks, Block) == Blocks.end(); };
            Slot = std::ranges::find_if(m_BlockInSlot, IsFree);
            *Slot = Blocks[Index];
            UnpackVisibilityBlock(m_Visibility->GetBlock(Blocks[Index]), GetSlot(static_cast<size_t>(Slot - m_BlockInSlot.begin())));
        }

        const size_t PlaceInBlock = static_cast<size_t>(Places[Index] % m_Visibility->m_PlacesPerBlock);
        Found[Index] = GetSlot(static_cast<size_t>(Slot - m_BlockInSlot.begin())).data() + PlaceInBlock * m_PlaceSize;
    }

    return Found;
}

// ---- which places --------------------------------------------------------------------------------------------------

static constexpr size_t kPlacesToMix = PrecomputedVisibilityWorkspace::kSlotCount;

/** @brief Four stored places of the sun around a direction, and how much each counts. */
struct NearestPlaces
{
    std::array<int32_t, kPlacesToMix> m_Places;
    std::array<uint8_t, kPlacesToMix> m_Weights; // 255 together
};

/** @brief To length 1; nothing at all stays as it is. */
static Float4 NormalizeOrKeep(Float4 Value) noexcept
{
    static constexpr float kNothing = 1.0e-35f;
    const Float4 LengthSquared = LengthSquared3(Value);
    const Float4 Scaled = (InverseSquareRoot(LengthSquared) * Value) & IsLess(Float4::Splat(kNothing), LengthSquared);

    return Select(MaskXyz(), Scaled, Value);
}

/** @brief 0x140760040 with 0x140760190 (read). @param Direction the way the light goes. */
static NearestPlaces FindPlaces(const VisibilityHeader& Visibility, Float4 Direction) noexcept
{
    static constexpr float kInversePi = std::numbers::inv_pi_v<float>;
    static constexpr float kInverseTwoPi = 0.5f * std::numbers::inv_pi_v<float>;
    static constexpr float kByteMax = 255.0f;
    const Float4 ToSun = NormalizeOrKeep(Float4::Zero() - NormalizeOrKeep(Direction));

    // Between which two rings, from straight up.
    const int32_t LastRing = Visibility.m_RingCount - 1;
    const float Height = std::max(std::min(ToSun.Splat<1>().GetX(), 1.0f), -1.0f);
    const float RingPlace = acosf(Height) * (static_cast<float>(Visibility.m_RingCount) - 1.0f) * kInversePi;
    const int32_t Upper = std::clamp(static_cast<int32_t>(RingPlace), 0, LastRing);
    const int32_t Lower = std::clamp(static_cast<int32_t>(RingPlace) + 1, 0, LastRing);
    const float RingPart = RingPlace - static_cast<float>(Upper);

    // Between which two places of a ring.
    const float Turn = atan2f(ToSun.Splat<2>().GetX(), -ToSun.GetX()) * kInverseTwoPi + 0.5f;

    struct PlacesOfRing
    {
        int32_t m_First;
        int32_t m_Second;
        float m_Part;
    };

    const auto FindOnRing = [&Visibility, Turn](int32_t Ring) -> PlacesOfRing
    {
        const int32_t Count = Visibility.m_CountOfRing[Ring];
        const float Place = static_cast<float>(Count) * Turn;
        const int32_t First = std::max(std::min(static_cast<int32_t>(Place), Count - 1), 0);
        const int32_t Second = First + 1 < Count ? First + 1 : First + 1 - Count;

        return { Visibility.m_FirstOfRing[Ring] + First, Visibility.m_FirstOfRing[Ring] + Second, Place - static_cast<float>(First) };
    };

    const PlacesOfRing Above = FindOnRing(Upper);
    const PlacesOfRing Below = FindOnRing(Lower);
    const auto ToByte = [](float Weight) { return static_cast<uint8_t>(static_cast<int32_t>(Weight * kByteMax)); };

    NearestPlaces Nearest;
    Nearest.m_Places = { Above.m_First, Above.m_Second, Below.m_First, Below.m_Second };
    Nearest.m_Weights[1] = ToByte((1.0f - RingPart) * Above.m_Part);
    Nearest.m_Weights[2] = ToByte((1.0f - Below.m_Part) * RingPart);
    Nearest.m_Weights[3] = ToByte(Below.m_Part * RingPart);
    Nearest.m_Weights[0] = static_cast<uint8_t>(UINT8_MAX - Nearest.m_Weights[3] - Nearest.m_Weights[2] - Nearest.m_Weights[1]);

    return Nearest;
}

// ---- the shadow ----------------------------------------------------------------------------------------------------

bool SetDirectionalVisibility(const InputWorkspace& Workspace, PrecomputedVisibilityWorkspace& Precomputed, const float (&Direction)[4],
                              std::span<uint8_t> Visibility) noexcept
{
    const InputWorkspaceHeader* Header = GetInputWorkspaceHeader(&Workspace);

    if (Header == nullptr || Visibility.size() < static_cast<size_t>(Header->m_ClusterCount))
    {
        return false;
    }

    static constexpr uint32_t kBitsPerByte = 8;
    const uint32_t PerByte = static_cast<uint32_t>(Precomputed.GetData().m_ClustersPerByte);
    const uint32_t Bits = kBitsPerByte / PerByte;
    const uint32_t Most = (1u << Bits) - 1;
    const NearestPlaces Nearest = FindPlaces(Precomputed.GetData(), _mm_loadu_ps(Direction));
    const auto Stored = Precomputed.Find(Nearest.m_Places);

    for (uint32_t Cluster = 0; Cluster < static_cast<uint32_t>(Header->m_ClusterCount); ++Cluster)
    {
        const uint32_t Shift = Cluster % PerByte * Bits;
        uint32_t Sum = 0;

        for (size_t Place = 0; Place < kPlacesToMix; ++Place)
        {
            Sum += Nearest.m_Weights[Place] * (Stored[Place][Cluster / PerByte] >> Shift & Most);
        }

        Visibility[Cluster] = static_cast<uint8_t>(Sum / Most);
    }

    return true;
}

} // namespace Enlighten
