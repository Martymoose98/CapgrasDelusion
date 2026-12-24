#include "game/AreaMaps.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <numeric>

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansPerDegree = kPi / 180.0f;

/**
 * @brief 0x1412060F0 (measured), in its order; retail has the names of widgets in the place of the hashes, and some fields more. The names
 * are in slot 9 of the 36 classes MinimapWidget_* (read). Text 30033600 stands for a place that the player does not know yet; map_signs has
 * what comes in its place.
 */
static constexpr AreaMap kMaps[] = {
    { 0x63ECE35A, { -140, -140 }, { 140, 140 }, 0, { 450, 272 }, { 0, 0 }, 707, 6420000, { 6423400 }, { 6423300 }, { 6423500 } },
    { 0x845F3F69, { -25, -25 }, { 25, 25 }, 90, { 453, 250 }, { 0, 0 }, 707, 6420100, { 6420000 }, {}, {} },
    { 0xD58514E2, { -340, -340 }, { 250, 250 }, 0, { 746, 301 }, { 0, 0 }, 712, 6420200, { 6423500, 6420400 }, {}, { 6420300 } },
    { 0xC33065E2, { -135, -90 }, { 115, 90 }, 0, { 843, 347 }, { 0, 0 }, 713, 6420300, { 6420200 }, { 30033400 }, {} },
    { 0x12215FC7, { -155, -135 }, { 140, 135 }, 0, { 750, 136 }, { 0, 0 }, 714, 6420400, {}, { 6420500 }, { 6420200 } },
    { 0x12215FC4, { -35, -125 }, { 45, 55 }, 0, { 760, 136 }, { 0, 0 }, 714, 6420500, {}, { 6420400 }, {} },
    { 0x04C8E226, { -260, -300 }, { 260, 300 }, 0, { 625, 120 }, { 0, 0 }, 725, 6423600, { 6423500 }, {}, { 6420800, 30033600 } },
    { 0x04C8E225, { -70, -80 }, { 70, 80 }, 0, { 613, 90 }, { 0, 0 }, 709, 6420600, {}, { 6421100 }, { 6421000, 30033600 } },
    { 0x04C8E226, { -260, -300 }, { 260, 300 }, 0, { 625, 120 }, { 0, 0 }, 725, 6420700, { 6423500 }, {}, { 6420800, 30033600 } },
    { 0x7751BD8B, { -50, -50 }, { 50, 50 }, 0, { 614, 116 }, { 0, 0 }, 709, 6420800, { 6423600 }, {}, { 6420700, 6420600 } },
    { 0x7751BD8B, { -50, -50 }, { 50, 50 }, 0, { 614, 116 }, { 0, 0 }, 709, 6420900, { 6423600 }, {}, { 6420700, 6420600 } },
    { 0x7751BD8B, { -50, -50 }, { 50, 50 }, 0, { 614, 116 }, { 0, 0 }, 709, 6421000, { 6423600 }, {}, { 6420700, 6420600 } },
    { 0xF0C418C5, { -15, -55 }, { 15, -1 }, 0, { 610, 113 }, { 0, 0 }, 709, 6421100, { 6420600, 6423200 }, {}, {} },
    { 0x4DC4E1F9, { -195, -120 }, { 125, 140 }, 0, { 311, 510 }, { 0, 0 }, 711, 6421200, {}, { 6423300 }, {} },
    { 0xD4C02782, { -140, -100 }, { 120, 170 }, 0, { 443, 96 }, { 0, 0 }, 716, 6421300, {}, { 6423400 }, { 6421400 } },
    { 0x30F69A76, { -140, -80 }, { 130, 70 }, 0, { 472, 69 }, { 0, 0 }, 716, 6421400, {}, {}, { 6421300 } },
    { 0x2EAD5C15, { -35, -80 }, { 60, -40 }, 0, { 472, 69 }, { 0, 0 }, 716, 6421500, {}, {}, {} },
    { 0x30F69A75, { -100, -160 }, { 50, 150 }, 0, { 472, 69 }, { 0, 0 }, 716, 6421600, {}, {}, { 6421900 } },
    { 0x30F69A74, { -130, -260 }, { 100, 130 }, 0, { 472, 69 }, { 0, 0 }, 716, 6421700, { 6421700 }, {}, {} },
    { 0x30F69A73, { -130, 60 }, { 100, 290 }, 0, { 472, 69 }, { 0, 0 }, 716, 6421700, { 6421800 }, { 6421700 }, {} },
    { 0xC0DB1C58, { -60, -90 }, { 98, 90 }, 90, { 472, 69 }, { 75, -75 }, 716, 6421900, {}, {}, {} },
    { 0xC0DB1C5B, { -60, -90 }, { 98, 90 }, 90, { 472, 69 }, { 75, -75 }, 716, 6421800, {}, { 6421700 }, {} },
    { 0x2EAD5C14, { 95, -40 }, { 125, 40 }, 90, { 472, 69 }, { 992, -989 }, 716, 6421400, {}, {}, {} },
    { 0xC931F2EF, { -50, -70 }, { 50, 70 }, 0, { 508, 405 }, { 0, 0 }, 717, 6422000, { 6423300 }, {}, { 6422100 } },
    { 0xC931F2EC, { -18, -18 }, { 18, 18 }, 0, { 510, 407 }, { 0, 0 }, 717, 6422100, { 6422000 }, {}, {} },
    { 0x2BE5F3F1, { -130, -214 }, { 110, -83 }, 0, { 498, 404 }, { 0, 0 }, 719, 6422200, { 6422300 }, {}, { 6422000 } },
    { 0x2BE5F3F2, { -130, -65 }, { 110, 66 }, 0, { 498, 404 }, { 0, 0 }, 719, 6422300, {}, {}, { 6422200, 6422400 } },
    { 0x2BE5F3F3, { -130, 82 }, { 110, 213 }, 0, { 498, 404 }, { 0, 0 }, 719, 6422400, { 6422300, 6422500 }, {}, {} },
    { 0x2CE5F563, { -22, -22 }, { 22, 22 }, 0, { 504, 410 }, { 0, 0 }, 719, 6422500, {}, {}, { 6422400 } },
    { 0x05F54A69, { -120, -120 }, { 230, 230 }, 0, { 150, 181 }, { 0, 0 }, 710, 6422600, { 6423400 }, {}, {} },
    { 0x0C6941AA, { -80, -70 }, { 80, 100 }, 0, { 297, 119 }, { 0, 0 }, 718, 6422700, {}, { 6423400, 6423200 }, {} },
    { 0x92ECFDB4, { -50, -140 }, { 50, 140 }, 0, { 408, 73 }, { 0, 0 }, 721, 6422800, { 6422900, 6421100 }, {}, {} },
    { 0x92ECFDB7, { -40, -270 }, { 40, 145 }, 0, { 408, 73 }, { 0, 0 }, 721, 6422900, { 6423000, 6422800 }, {}, {} },
    { 0x92ECFDB6, { -80, -5 }, { 80, 150 }, 0, { 408, 73 }, { 0, 0 }, 721, 6423000, { 6422900 }, {}, {} },
    { 0x92ECFDB1, { -20, -120 }, { 20, 135 }, 0, { 408, 73 }, { 0, 0 }, 721, 6423100, { 6423000 }, {}, {} },
    { 0xBDD94B23, { -40, -40 }, { 40, 40 }, 0, { -100, -100 }, { 0, 0 }, 727, 6423200, {}, {}, {} },
    { 0xE26F4E66, { -170, -170 }, { 170, 170 }, 0, { 423, 357 }, { 0, 0 }, 724, 6423300, { 6421200, 6422000 }, {}, { 6420000 } },
    { 0x7D1A5998, { -400, -300 }, { 400, 300 }, 0, { 345, 180 }, { 0, 0 }, 723, 6423400,
      { 6422700, 6421300 }, { 30033600, 6420000 }, { 6422600 } },
    { 0x3BB3372A, { -200, -165 }, { 200, 165 }, 0, { 566, 254 }, { 0, 0 }, 725, 6423500, { 6420000, 6423600, 6420200 }, {}, {} },
    { 0x4DC4E1F9, { -195, -120 }, { 125, 140 }, 0, { 311, 510 }, { -401, 134 }, 711, 6421200, {}, { 6423300 }, {} },
    { 0xBDD94B23, { -195, -120 }, { 125, 140 }, 0, { 311, 510 }, { -401, 134 }, 707, 6420000, {}, {}, {} },
};

static_assert(std::size(kMaps) == AreaMap::kCount);

/**
 * @brief What the book has in the place of the small map's: the name of the picture's file (+0x58 of the table at 0x1412060F0, measured)
 * and the names on it, which are in slot 3 of the 38 classes MenuMapWidget_* (read).
 */
struct BookPicture
{
    uint32_t m_Hash;
    AreaMap::Names m_CentreNames;
    AreaMap::Names m_LeftNames;
    AreaMap::Names m_RightNames;
};

static constexpr BookPicture kBookPictures[] = {
    { 0x168837C2, { 6423400, 6423500 }, { 6423300 }, {} },
    { 0x8B7A89F1, { 6420000 }, {}, {} },
    { 0xB78E4FAA, { 6420400, 6420300 }, {}, { 6423500 } },
    { 0x75E6A15A, { 6420200 }, { 30033400 }, {} },
    { 0x61C2335F, { 6420200, 6420500 }, {}, {} },
    { 0x61C2335C, {}, { 6420400 }, {} },
    { 0x45970C6E, {}, { 6423500, 6420800 }, { 30033600 } },
    { 0x45970C6D, {}, { 6421100 }, { 6421000, 6423400 } },
    { 0x45970C6E, {}, { 6423500, 6420800 }, { 30033600 } },
    { 0x3A7089B3, { 30032000 }, {}, { 6420700 } },
    { 0x3A7089B0, {}, {}, {} },
    { 0x3A7089B1, {}, {}, { 6420600 } },
    { 0x2C216EFD, { 0, 6423200 }, { 6420600 }, {} }, // the file has only the second place
    { 0x93C426B1, {}, { 6423300 }, {} },
    { 0xC14DB4EA, {}, { 6423400 }, { 6421400 } },
    { 0x4E6E4CDE, {}, {}, { 6421300 } },
    { 0xF49ACD0D, {}, {}, {} },
    { 0x4E6E4CDD, {}, {}, { 6421900 } },
    { 0x4E6E4CDC, {}, {}, { 6421700 } },
    { 0x4E6E4CDB, { 6421800 }, { 6421700 }, {} },
    { 0x4806F070, {}, {}, {} },
    { 0x4806F073, { 6421700 }, {}, {} },
    { 0xF49ACD0C, {}, {}, {} },
    { 0xF81EABF7, { 6423300 }, {}, { 6422100 } },
    { 0xF81EABF4, { 6422000 }, {}, {} },
    { 0xBD1D2719, { 6422000 }, {}, { 6422300 } },
    { 0xBD1D271A, { 6422200 }, {}, { 6422400 } },
    { 0xBD1D271B, {}, { 6422300 }, { 6422500 } },
    { 0xBE1D288B, {}, {}, { 6422400 } },
    { 0x7E2038B1, { 6423400 }, {}, {} },
    { 0x0F500262, {}, { 6423400 }, {} },
    { 0x3755F5EC, {}, {}, { 6422900, 6421100 } },
    { 0x3755F5EF, {}, {}, { 6423000, 6422800 } },
    { 0x3755F5EE, { 6422900 }, {}, {} },
    { 0x3755F5E9, {}, {}, { 6423000 } },
    { 0x53D0AC5B, {}, {}, {} },
    { 0x14209BDE, { 6421200, 6422000 }, {}, { 6420000 } },
    { 0xD3E8C1E0, { 6422700, 6421300, 6420000 }, { 30033600 }, { 6422600 } },
    { 0x53F4A3D2, { 6420000, 6423600, 6420200 }, {}, {} },
    { 0x93C426B1, {}, { 6423300 }, {} },
    { 0x53D0AC5B, {}, {}, {} },
};

static_assert(std::size(kBookPictures) == AreaMap::kCount);

const AreaMap* AreaMap::GetInBook(int32_t Number) noexcept
{
    static const std::array<AreaMap, kCount> s_Maps = [](void)
    {
        static constexpr float kBookShare = 560.0f / 720.0f; // of the small map's size, for the one place that was measured

        std::array<AreaMap, kCount> Maps = {};

        for (size_t Index = 0; Index < Maps.size(); ++Index)
        {
            const BookPicture& Book = kBookPictures[Index];
            AreaMap& Map = Maps[Index];
            Map = kMaps[Index];
            Map.m_PictureHash = Book.m_Hash;
            Map.m_Offset = { Map.m_Offset.m_X * kBookShare, Map.m_Offset.m_Y * kBookShare }; // inferred: only four maps have one
            Map.m_CentreNames = Book.m_CentreNames;
            Map.m_LeftNames = Book.m_LeftNames;
            Map.m_RightNames = Book.m_RightNames;
        }

        return Maps;
    }();

    return Number >= 0 && Number < kCount ? &s_Maps[static_cast<size_t>(Number)] : nullptr;
}

const AreaMap* AreaMap::Get(int32_t Number) noexcept
{
    return Number >= 0 && Number < kCount ? &kMaps[Number] : nullptr;
}

tp::tanda::Vector2 AreaMap::GetShare(const tp::K_MATH::CVector& Place) const noexcept
{
    static constexpr int32_t kSunkenHarbour = 39; // its fight goes on far out on the sea, beyond the picture
    static constexpr float kFarthestZ = 82.0f;

    const float X = Place.m_X;
    const bool IsSunken = this == &kMaps[kSunkenHarbour] || this == GetInBook(kSunkenHarbour);
    const float Z = IsSunken ? std::min(Place.m_Z, kFarthestZ) : Place.m_Z;
    const float Turn = m_TurnDegrees * kRadiansPerDegree;
    const float TurnedX = X * std::cos(Turn) - Z * std::sin(Turn);
    const float TurnedZ = X * std::sin(Turn) + Z * std::cos(Turn);

    return { (TurnedX - std::midpoint(m_Corner[0], m_OtherCorner[0])) / std::abs(m_OtherCorner[0] - m_Corner[0]),
             (TurnedZ - std::midpoint(m_Corner[1], m_OtherCorner[1])) / std::abs(m_OtherCorner[1] - m_Corner[1]) };
}

float AreaMap::GetTurn(const tp::K_MATH::CVector& Forward) const noexcept
{
    static constexpr float kFromDownToRight = 1.5f * kPi;
    static constexpr float kFullTurn = 2.0f * kPi;

    const float Start = kFromDownToRight + m_TurnDegrees * kRadiansPerDegree;
    const float Length = std::hypot(Forward.m_X, Forward.m_Z);

    if (Length <= 0.0f)
    {
        return Start;
    }

    const float FromRight = std::acos(std::clamp(Forward.m_X / Length, -1.0f, 1.0f));

    return Start + (Forward.m_Z < 0.0f ? kFullTurn - FromRight : FromRight);
}
