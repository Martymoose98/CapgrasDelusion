#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>

#include "capgras/Log.h"
#include "wwise/AkVorbisDecoder.h"

static constexpr uint32_t kBitsPerByte = 8;
static constexpr uint32_t kMaxRead = 32;

uint32_t AkBitReader::Peek(uint32_t Count) const noexcept
{
    uint64_t Value = 0;
    const size_t FirstByte = m_Position / kBitsPerByte;

    for (size_t Index = 0; Index <= kMaxRead / kBitsPerByte && FirstByte + Index < m_Bytes.size(); ++Index)
    {
        Value |= uint64_t{ m_Bytes[FirstByte + Index] } << (Index * kBitsPerByte);
    }

    return static_cast<uint32_t>((Value >> (m_Position % kBitsPerByte)) & ((uint64_t{ 1 } << Count) - 1));
}

uint32_t AkBitReader::Read(uint32_t Count) noexcept
{
    const uint32_t Value = Peek(Count);
    m_Position += Count;

    return Value;
}

/** @brief The specification's ilog: how many bits a number has. */
static uint32_t CountBits(uint32_t Value) noexcept
{
    return static_cast<uint32_t>(std::bit_width(Value));
}

/** @brief The specification's own packed float: 21 bits of mantissa, 10 of exponent, a sign. */
static float UnpackFloat(uint32_t Bits) noexcept
{
    static constexpr uint32_t kMantissaMask = 0x1FFFFF;
    static constexpr uint32_t kMantissaBits = 21;
    static constexpr uint32_t kExponentMask = 0x3FF;
    static constexpr int32_t kExponentBias = 788;
    static constexpr uint32_t kSignBit = 0x80000000;

    const float Mantissa = static_cast<float>(Bits & kMantissaMask);
    const int32_t Exponent = static_cast<int32_t>((Bits >> kMantissaBits) & kExponentMask) - kExponentBias;

    return std::ldexp((Bits & kSignBit) != 0 ? -Mantissa : Mantissa, Exponent);
}

/** @brief The largest number whose power of Dimensions is not above EntryCount. */
static uint32_t GetLatticeSize(uint32_t EntryCount, uint32_t Dimensions) noexcept
{
    const auto Fits = [EntryCount, Dimensions](uint32_t Side)
    {
        uint64_t Product = 1;

        for (uint32_t Index = 0; Index < Dimensions && Product <= EntryCount; ++Index)
        {
            Product *= Side;
        }

        return Product <= EntryCount;
    };

    uint32_t Side = 1;

    while (Fits(Side + 1))
    {
        ++Side;
    }

    return Side;
}

bool AkVorbisCodebook::Unpack(AkBitReader& Bits)
{
    static constexpr uint32_t kDimensionBits = 4;
    static constexpr uint32_t kEntryCountBits = 14;
    static constexpr uint32_t kLengthBits = 5;
    static constexpr uint32_t kLengthWidthBits = 3;
    static constexpr uint32_t kMaxLength = 32;
    static constexpr uint32_t kFloatBits = 32;
    static constexpr uint32_t kValueWidthBits = 4;

    m_Dimensions = Bits.Read(kDimensionBits);
    m_EntryCount = Bits.Read(kEntryCountBits);

    if (m_Dimensions == 0 || m_EntryCount == 0)
    {
        return false;
    }

    std::vector<uint8_t> Lengths(m_EntryCount, 0); // 0: the entry is not used

    if (Bits.ReadFlag()) // ordered: how many entries there are of each length
    {
        uint32_t Length = Bits.Read(kLengthBits) + 1;

        for (uint32_t Entry = 0; Entry < m_EntryCount; ++Length)
        {
            const uint32_t Count = Bits.Read(CountBits(m_EntryCount - Entry));

            if (Count > m_EntryCount - Entry || Length > kMaxLength)
            {
                return false;
            }

            std::fill_n(Lengths.begin() + Entry, Count, static_cast<uint8_t>(Length));
            Entry += Count;
        }
    }
    else
    {
        const uint32_t Width = Bits.Read(kLengthWidthBits);
        const bool IsSparse = Bits.ReadFlag();

        for (uint8_t& Length : Lengths)
        {
            if (!IsSparse || Bits.ReadFlag())
            {
                Length = static_cast<uint8_t>(Bits.Read(Width) + 1);
            }
        }
    }

    if (Bits.ReadFlag()) // every dimension of an entry takes one of a few values
    {
        const float Minimum = UnpackFloat(Bits.Read(kFloatBits));
        const float Step = UnpackFloat(Bits.Read(kFloatBits));
        const uint32_t ValueWidth = Bits.Read(kValueWidthBits) + 1;
        const bool IsRunningSum = Bits.ReadFlag();
        std::vector<float> Lattice(GetLatticeSize(m_EntryCount, m_Dimensions));

        for (float& Value : Lattice)
        {
            Value = Minimum + Step * static_cast<float>(Bits.Read(ValueWidth));
        }

        m_Values.resize(size_t{ m_EntryCount } * m_Dimensions);

        for (uint32_t Entry = 0; Entry < m_EntryCount; ++Entry)
        {
            uint32_t Remaining = Entry;
            float Sum = 0.0f;

            for (uint32_t Dimension = 0; Dimension < m_Dimensions; ++Dimension)
            {
                const float Value = Lattice[Remaining % Lattice.size()] + Sum;
                m_Values[size_t{ Entry } * m_Dimensions + Dimension] = Value;
                Sum = IsRunningSum ? Value : 0.0f;
                Remaining /= static_cast<uint32_t>(Lattice.size());
            }
        }
    }

    return !Bits.IsPastEnd() && BuildWords(Lengths);
}

/** @brief Gives every entry the lowest free word of its length, in the order of the entries, as the specification says. */
bool AkVorbisCodebook::BuildWords(const std::vector<uint8_t>& Lengths)
{
    static constexpr uint32_t kMaxLength = 32;

    uint32_t NextFree[kMaxLength + 1] = {}; // the next word of a length, its first bit highest; 0: none
    bool IsFirst = true;

    m_Words.clear();

    for (uint32_t Entry = 0; Entry < Lengths.size(); ++Entry)
    {
        const uint32_t Length = Lengths[Entry];

        if (Length == 0)
        {
            continue;
        }

        uint32_t Word = 0;

        if (IsFirst)
        {
            for (uint32_t Shorter = 1; Shorter <= Length; ++Shorter)
            {
                NextFree[Shorter] = 1u << (kMaxLength - Shorter);
            }

            IsFirst = false;
        }
        else
        {
            uint32_t From = Length;

            while (From > 0 && NextFree[From] == 0)
            {
                --From;
            }

            if (From == 0)
            {
                return false; // more words than fit
            }

            Word = NextFree[From];
            NextFree[From] = 0;

            for (uint32_t Longer = Length; Longer > From; --Longer)
            {
                NextFree[Longer] = Word + (1u << (kMaxLength - Longer));
            }
        }

        uint32_t Reversed = 0;

        for (uint32_t Bit = 0; Bit < kMaxLength; ++Bit)
        {
            Reversed |= ((Word >> Bit) & 1) << (kMaxLength - 1 - Bit);
        }

        m_Words.push_back({ Reversed, static_cast<int32_t>(Entry), static_cast<uint8_t>(Length) });
    }

    std::stable_sort(m_Words.begin(), m_Words.end(), [](const auto& Left, const auto& Right) { return Left.m_Length < Right.m_Length; });
    m_Fast.assign(size_t{ 1 } << kFastBits, -1);

    for (size_t Index = 0; Index < m_Words.size() && m_Words[Index].m_Length <= kFastBits; ++Index)
    {
        for (uint32_t Bits = m_Words[Index].m_Bits; Bits < m_Fast.size(); Bits += 1u << m_Words[Index].m_Length)
        {
            m_Fast[Bits] = static_cast<int16_t>(Index);
        }
    }

    return true;
}

int32_t AkVorbisCodebook::DecodeEntry(AkBitReader& Bits) const noexcept
{
    const uint32_t Next = Bits.Peek(kMaxRead);
    const int16_t Fast = m_Fast.empty() ? int16_t{ -1 } : m_Fast[Next & ((1u << kFastBits) - 1)];

    if (Fast >= 0)
    {
        Bits.Skip(m_Words[Fast].m_Length);
        return m_Words[Fast].m_Entry;
    }

    for (const Word& Candidate : m_Words)
    {
        const uint32_t Mask = static_cast<uint32_t>((uint64_t{ 1 } << Candidate.m_Length) - 1);

        if (Candidate.m_Length > kFastBits && (Next & Mask) == Candidate.m_Bits)
        {
            Bits.Skip(Candidate.m_Length);
            return Candidate.m_Entry;
        }
    }

    return kNoEntry;
}

bool AkVorbisCodebookMgr::Load(const std::string& ProgramPath)
{
    // The first two books are enough to know the place; that all of them can be read after each other proves it.
    static constexpr uint8_t kSignature[] = { 0x91, 0x00, 0x58, 0x53, 0x55, 0x75, 0x75, 0x00, 0x91, 0x01, 0x58, 0x00 };
    static constexpr size_t kBookCount = 598;
    static constexpr size_t kTableSize = 71991;

    std::ifstream Program(ProgramPath, std::ios::binary);
    const std::vector<uint8_t> Bytes((std::istreambuf_iterator<char>(Program)), std::istreambuf_iterator<char>());
    const auto Found = std::search(Bytes.begin(), Bytes.end(), std::begin(kSignature), std::end(kSignature));

    m_Books.clear();

    if (Found == Bytes.end() || static_cast<size_t>(Bytes.end() - Found) < kTableSize)
    {
        capgras::Log("no codebooks for the sound: %s", Bytes.empty() ? "the game's program is not there" : "the game's program has none");
        return false;
    }

    const std::span<const uint8_t> Table(&*Found, kTableSize);
    size_t Offset = 0;

    while (m_Books.size() < kBookCount && Offset < Table.size())
    {
        AkBitReader Bits(Table.subspan(Offset));
        AkVorbisCodebook Book;

        if (!Book.Unpack(Bits))
        {
            break;
        }

        // A book that ends with a full byte is followed by an empty one.
        m_Books.push_back(std::move(Book));
        Offset += Bits.GetPosition() / kBitsPerByte + 1;
    }

    if (m_Books.size() != kBookCount || Offset != kTableSize)
    {
        capgras::Log("the codebooks for the sound end after %zu of %zu", m_Books.size(), kBookCount);
        m_Books.clear();
    }

    return !m_Books.empty();
}
