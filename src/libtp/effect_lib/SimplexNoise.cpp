#include "libtp/effect_lib/SimplexNoise.h"

#include <cmath>
#include <cstdint>

namespace tp::effect_lib
{

/** @brief Ken Perlin's own order of the numbers from 0 to 255, which nearly every noise uses. */
static constexpr uint8_t kPermutation[] = {
    151, 160, 137, 91, 90, 15, 131, 13, 201, 95, 96, 53, 194, 233, 7, 225, 140, 36, 103, 30, 69, 142, 8, 99, 37, 240, 21, 10, 23, 190, 6,
    148, 247, 120, 234, 75, 0, 26, 197, 62, 94, 252, 219, 203, 117, 35, 11, 32, 57, 177, 33, 88, 237, 149, 56, 87, 174, 20, 125, 136, 171,
    168, 68, 175, 74, 165, 71, 134, 139, 48, 27, 166, 77, 146, 158, 231, 83, 111, 229, 122, 60, 211, 133, 230, 220, 105, 92, 41, 55, 46,
    245, 40, 244, 102, 143, 54, 65, 25, 63, 161, 1, 216, 80, 73, 209, 76, 132, 187, 208, 89, 18, 169, 200, 196, 135, 130, 116, 188, 159,
    86, 164, 100, 109, 198, 173, 186, 3, 64, 52, 217, 226, 250, 124, 123, 5, 202, 38, 147, 118, 126, 255, 82, 85, 212, 207, 206, 59, 227,
    47, 16, 58, 17, 182, 189, 28, 42, 223, 183, 170, 213, 119, 248, 152, 2, 44, 154, 163, 70, 221, 153, 101, 155, 167, 43, 172, 9, 129,
    22, 39, 253, 19, 98, 108, 110, 79, 113, 224, 232, 178, 185, 112, 104, 218, 246, 97, 228, 251, 34, 242, 193, 238, 210, 144, 12, 191,
    179, 162, 241, 81, 51, 145, 235, 249, 14, 239, 107, 49, 192, 214, 31, 181, 199, 106, 157, 184, 84, 204, 176, 115, 121, 50, 45, 127, 4,
    150, 254, 138, 236, 205, 93, 222, 114, 67, 29, 24, 72, 243, 141, 128, 195, 78, 66, 215, 61, 156, 180,
};

static constexpr uint32_t kByteMask = 0xFF;
static constexpr int kCorners = 5;
static constexpr float kReach = 0.6f;     // of a corner, squared
static constexpr float kAmplitude = 27.0f; // brings the sum to about -1 to 1

/** @brief The offsets of the three in 0x140D0CA70. */
static constexpr float kTimeOffsets[] = { 0.13651431f, 1.21688f, 2.5564001f };

static uint32_t Permute(uint32_t Index) noexcept
{
    return kPermutation[Index & kByteMask];
}

/** @brief The middles of the 32 edges of a cube in four dimensions: one number is 0, the others are 1 or -1. */
static Vector4 GetGradient(uint32_t Index) noexcept
{
    constexpr uint32_t kSignsPerAxis = 8;
    const uint32_t ZeroAxis = Index / kSignsPerAxis;
    const float First = (Index & 4) != 0 ? -1.0f : 1.0f;
    const float Second = (Index & 2) != 0 ? -1.0f : 1.0f;
    const float Third = (Index & 1) != 0 ? -1.0f : 1.0f;

    switch (ZeroAxis)
    {
    case 0:
        return { 0.0f, First, Second, Third };
    case 1:
        return { First, 0.0f, Second, Third };
    case 2:
        return { First, Second, 0.0f, Third };
    default:
        return { First, Second, Third, 0.0f };
    }
}

static int32_t GetFloor(float Value) noexcept
{
    return Value > 0.0f ? static_cast<int32_t>(Value) : static_cast<int32_t>(Value) - 1;
}

/** @brief What one corner of the simplex adds. */
static float GetCorner(const Vector4& Away, uint32_t Hash) noexcept
{
    constexpr uint32_t kGradients = 32;
    const float Left = (((kReach - Away.m_X * Away.m_X) - Away.m_Y * Away.m_Y) - Away.m_Z * Away.m_Z) - Away.m_W * Away.m_W;

    if (Left < 0.0f)
    {
        return 0.0f;
    }

    const Vector4 Product = GetGradient(Hash % kGradients) * Away;
    const float Sum = (Product.m_Y + Product.m_W) + (Product.m_X + Product.m_Z);

    return Sum * ((Left * Left) * (Left * Left));
}

float GetSimplexNoise(float X, float Y, float Z, float W) noexcept
{
    static const float s_Skew = (sqrtf(5.0f) - 1.0f) * 0.25f;
    static const float s_Unskew = (5.0f - sqrtf(5.0f)) / 20.0f;

    const float Shift = (((X + Y) + Z) + W) * s_Skew;
    const int32_t CellX = GetFloor(Shift + X);
    const int32_t CellY = GetFloor(Shift + Y);
    const int32_t CellZ = GetFloor(Shift + Z);
    const int32_t CellW = GetFloor(Shift + W);

    const float Back = static_cast<float>(CellX + CellY + CellW + CellZ) * s_Unskew;
    const Vector4 First = { X - (static_cast<float>(CellX) - Back), Y - (static_cast<float>(CellY) - Back),
                            Z - (static_cast<float>(CellZ) - Back), W - (static_cast<float>(CellW) - Back) };

    // The order of the four numbers says which corners the point lies between.
    const int RankX = (First.m_X > First.m_Y) + (First.m_X > First.m_Z) + (First.m_X > First.m_W);
    const int RankY = (First.m_X <= First.m_Y) + (First.m_Y > First.m_Z) + (First.m_Y > First.m_W);
    const int RankZ = (First.m_X <= First.m_Z) + (First.m_Y <= First.m_Z) + (First.m_Z > First.m_W);
    const int RankW = (First.m_X <= First.m_W) + (First.m_Y <= First.m_W) + (First.m_Z <= First.m_W);

    float Corners[kCorners] = {};

    for (int Corner = 0; Corner < kCorners; ++Corner)
    {
        const int Needed = kCorners - 1 - Corner;
        const int StepX = RankX >= Needed;
        const int StepY = RankY >= Needed;
        const int StepZ = RankZ >= Needed;
        const int StepW = RankW >= Needed;
        const float Offset = s_Unskew * static_cast<float>(Corner);

        const auto GetAway = [Offset](float Start, int Step) { return Start - static_cast<float>(Step) + Offset; };
        const Vector4 Away = { GetAway(First.m_X, StepX), GetAway(First.m_Y, StepY), GetAway(First.m_Z, StepZ), GetAway(First.m_W, StepW) };

        const auto GetStart = [](int32_t Cell, int Step) -> uint32_t
        { return (static_cast<uint32_t>(Cell) & kByteMask) + static_cast<uint32_t>(Step); };

        const uint32_t Hash = Permute(
            GetStart(CellX, StepX) + Permute(GetStart(CellY, StepY) + Permute(GetStart(CellZ, StepZ) + Permute(GetStart(CellW, StepW)))));

        Corners[Corner] = GetCorner(Away, Hash);
    }

    return ((((Corners[1] + Corners[0]) + Corners[2]) + Corners[3]) + Corners[4]) * kAmplitude;
}

Vector4 GetTurbulence(const Vector4& Place, float Time, float Scale) noexcept
{
    const Vector4 Point = Place * Scale;

    return { GetSimplexNoise(Point.m_X, Point.m_Y, Point.m_Z, Time + kTimeOffsets[0]),
             GetSimplexNoise(Point.m_X, Point.m_Y, Point.m_Z, Time + kTimeOffsets[1]),
             GetSimplexNoise(Point.m_X, Point.m_Y, Point.m_Z, Time + kTimeOffsets[2]), 0.0f };
}

} // namespace tp::effect_lib
