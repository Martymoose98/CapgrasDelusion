#include "enlighten/SolverParts.h"

#include <array>
#include <cmath>
#include <cstring>
#include <numbers>

#include "enlighten/GeoHash.h"

namespace Enlighten
{

/**
 * @brief The 256 directions that a byte can stand for: none at all, and 255 points spread evenly over the unit sphere, a Hammersley set.
 * Retail has them as a table (0x140CCA960) whose numbers were written down with six decimals; worked out like this, all are the same to
 * the last bit (measured).
 */
class DirectionTable
{
public:
    DirectionTable(void) noexcept
    {
        static constexpr size_t kPointCount = kSolverDirectionCount - 1;
        static constexpr int kIndexBits = 8;

        m_Directions[0] = Float4(0.0f, 0.0f, 0.0f, 1.0f);

        for (size_t Point = 0; Point < kPointCount; ++Point)
        {
            uint32_t Mirrored = 0; // the bits of the index the other way around

            for (int Bit = 0; Bit < kIndexBits; ++Bit)
            {
                Mirrored |= (static_cast<uint32_t>(Point) >> Bit & 1) << (kIndexBits - 1 - Bit);
            }

            const float Z = 2.0f * static_cast<float>(Mirrored) / static_cast<float>(kSolverDirectionCount) - 1.0f;
            const float Radius = sqrtf(1.0f - Z * Z);
            const float Angle = 2.0f * std::numbers::pi_v<float> * ((static_cast<float>(Point) + 0.5f) / static_cast<float>(kPointCount));
            const float X = Radius * static_cast<float>(cos(static_cast<double>(Angle)));
            const float Y = Radius * static_cast<float>(sin(static_cast<double>(Angle)));

            m_Directions[Point + 1] = Float4(Round(X), Round(Y), Round(Z), 1.0f);
        }
    }

    std::span<const Float4, kSolverDirectionCount> Get(void) const noexcept { return m_Directions; }

private:
    static float Round(float Value) noexcept
    {
        static constexpr double kDecimals = 1.0e6;

        return static_cast<float>(std::round(static_cast<double>(Value) * kDecimals) / kDecimals);
    }

    std::array<Float4, kSolverDirectionCount> m_Directions;
};

static const DirectionTable s_Directions;

std::span<const Float4, kSolverDirectionCount> GetSolverDirections(void) noexcept
{
    return s_Directions.Get();
}

const char* FindInputs(std::span<const Geo::GeoGuid> Systems, std::span<const int32_t> Sizes,
                       std::span<const InputLightingBuffer* const> Lighting, const InputLightingBuffer* Sky,
                       const InputLightingBuffer** Inputs) noexcept
{
    for (size_t Index = 0; Index < Systems.size(); ++Index)
    {
        const bool bIsSky = Systems[Index] == Geo::kEnvironmentGuid;
        const InputLightingBuffer* Input = bIsSky ? Sky : Lighting[Index];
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

bool UpdateInputHash(std::span<const InputLightingBuffer* const> Inputs, float& StoredHash) noexcept
{
    static constexpr uint32_t kSeed = 0xFAFAFAFA;
    static constexpr size_t kWordsPerGuid = sizeof(Geo::GeoGuid) / sizeof(uint32_t);
    uint32_t Hash = kSeed;

    for (const InputLightingBuffer* Input : Inputs)
    {
        const Geo::GeoGuid Id = Input != nullptr ? Input->m_SystemId : Geo::GeoGuid{};
        Hash = Geo::HashWords(&Id, kWordsPerGuid, Hash);
    }

    const bool bIsSame = memcmp(&StoredHash, &Hash, sizeof(Hash)) == 0; // as bits: some of them are no number
    memcpy(&StoredHash, &Hash, sizeof(Hash));

    return bIsSame;
}

} // namespace Enlighten
