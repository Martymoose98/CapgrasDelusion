#include "enlighten/GeoHash.h"

#include <bit>
#include <cstring>

namespace Geo
{

static constexpr uint32_t kStart = 0xDEADBEEF; // lookup3's own
static constexpr size_t kWordsPerRound = 3;

uint32_t HashWords(const void* Words, size_t Count, uint32_t Seed) noexcept
{
    const auto* Source = static_cast<const uint8_t*>(Words);

    const auto Take = [&Source](size_t Index)
    {
        uint32_t Word;
        memcpy(&Word, Source + Index * sizeof(uint32_t), sizeof(Word));

        return Word;
    };

    uint32_t A = kStart + static_cast<uint32_t>(Count * sizeof(uint32_t)) + Seed;
    uint32_t B = A;
    uint32_t C = A;

    while (Count > kWordsPerRound)
    {
        A += Take(0);
        B += Take(1);
        C += Take(2);

        // lookup3's mix()
        A = (A - C) ^ std::rotl(C, 4);
        C += B;
        B = (B - A) ^ std::rotl(A, 6);
        A += C;
        C = (C - B) ^ std::rotl(B, 8);
        B += A;
        A = (A - C) ^ std::rotl(C, 16);
        C += B;
        B = (B - A) ^ std::rotl(A, 19);
        A += C;
        C = (C - B) ^ std::rotl(B, 4);
        B += A;

        Source += kWordsPerRound * sizeof(uint32_t);
        Count -= kWordsPerRound;
    }

    if (Count == 0)
    {
        return C;
    }

    C += Count > 2 ? Take(2) : 0;
    B += Count > 1 ? Take(1) : 0;
    A += Take(0);

    // lookup3's final()
    C = (C ^ B) - std::rotl(B, 14);
    A = (A ^ C) - std::rotl(C, 11);
    B = (B ^ A) - std::rotl(A, 25);
    C = (C ^ B) - std::rotl(B, 16);
    A = (A ^ C) - std::rotl(C, 4);
    B = (B ^ A) - std::rotl(A, 14);
    C = (C ^ B) - std::rotl(B, 24);

    return C;
}

} // namespace Geo
