#include "wwise/AkVorbisDecoder.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"

static constexpr uint32_t kMaxChannels = 8;

#pragma pack(push, 1)

/** @brief A RIFF chunk's head. */
struct RiffChunk
{
    char m_Name[4];
    uint32_t m_Size;
};

/** @brief The "fmt " chunk of a Vorbis .wem (measured on the files, with the names of Wwise's own documentation where there are any). */
struct AkVorbisFormat
{
    uint16_t m_FormatTag; // 0xFFFF
    uint16_t m_ChannelCount;
    uint32_t m_SampleRate;
    uint32_t m_BytesPerSecond;
    uint16_t m_BlockAlign;
    uint16_t m_BitsPerSample;
    uint16_t m_ExtraSize;
    uint16_t m_Unknown;
    uint32_t m_ChannelMask;
    uint32_t m_FrameCount;
    uint32_t m_LoopStartOffset; // packets, from behind the setup's place on
    uint32_t m_LoopEndOffset;
    uint16_t m_LoopBeginExtra;
    uint16_t m_LoopEndExtra;
    uint32_t m_SeekTableSize;  // the setup packet follows the table
    uint32_t m_AudioOffset;    // the first packet of sound
    uint16_t m_MaxPacketSize;
    uint16_t m_LastGranuleExtra;
    uint32_t m_DecodeAllocSize;
    uint32_t m_DecodeAllocSize64;
    uint32_t m_CodebookHash;
    uint8_t m_BlockSizeBits[2]; // short and long
};

#pragma pack(pop)

static_assert(sizeof(AkVorbisFormat) == 66);

/** @brief The specification's floor 1: the curve under the spectrum, from a few points joined by lines. */
struct VorbisFloor
{
    struct Class
    {
        uint32_t m_Dimensions = 0;
        uint32_t m_SubclassBits = 0;
        uint32_t m_MasterBook = 0;
        int32_t m_Books[8] = {};
    };

    std::vector<uint8_t> m_Partitions; // a class each
    std::vector<Class> m_Classes;
    uint32_t m_Multiplier = 1;
    std::vector<uint32_t> m_Positions;
    std::vector<uint32_t> m_Sorted; // the points' numbers by position
    std::vector<uint32_t> m_Below;  // of every point: the nearest earlier one below it, and above it
    std::vector<uint32_t> m_Above;
};

/** @brief What is left of the spectrum when the curve is taken out. */
struct VorbisResidue
{
    static constexpr uint32_t kPassCount = 8;

    uint32_t m_Type = 0;
    uint32_t m_Begin = 0;
    uint32_t m_End = 0;
    uint32_t m_PartitionSize = 0;
    uint32_t m_ClassBook = 0;
    std::vector<std::array<int32_t, kPassCount>> m_Books; // by class and pass; -1 for none
};

struct VorbisMapping
{
    struct Coupling
    {
        uint32_t m_Magnitude;
        uint32_t m_Angle;
    };

    std::vector<Coupling> m_Couplings;
    std::array<uint8_t, kMaxChannels> m_Mux = {};
    std::vector<uint8_t> m_Floors; // by submap
    std::vector<uint8_t> m_Residues;
};

struct VorbisMode
{
    bool m_bLong = false;
    uint32_t m_Mapping = 0;
};

/** @brief One sound's setup and what is carried from block to block. */
class AkVorbisStream
{
public:
    AkVorbisStream(const AkVorbisFormat& Format, const AkVorbisCodebookMgr& Library);

    bool ReadSetup(std::span<const uint8_t> Packet);

    /** @brief Decodes one packet. The kinds of its neighbours give the shape of its ends. */
    bool DecodePacket(std::span<const uint8_t> Packet, bool IsPreviousLong, bool IsNextLong);

    /** @brief What DecodePacket has made: a block of one channel, to be added to its neighbours' where they overlap. */
    const std::vector<float>& GetBlock(uint32_t Channel) const noexcept { return m_Blocks[Channel]; }

    bool IsLong(std::span<const uint8_t> Packet) const noexcept { return !m_Modes.empty() && m_Modes[PeekMode(Packet)].m_bLong; }
    uint32_t GetBlockSize(bool IsLong) const noexcept { return m_BlockSizes[IsLong ? 1 : 0]; }

private:
    bool ReadFloor(AkBitReader& Bits);
    bool ReadResidue(AkBitReader& Bits);
    bool ReadMapping(AkBitReader& Bits);
    const AkVorbisCodebook* GetBook(uint32_t Number) const noexcept { return Number < m_Books.size() ? m_Books[Number] : nullptr; }

    uint32_t PeekMode(std::span<const uint8_t> Packet) const noexcept;
    bool DecodeFloor(AkBitReader& Bits, const VorbisFloor& Floor, uint32_t Half, std::vector<float>& Curve);
    void DecodeResidue(AkBitReader& Bits, const VorbisResidue& Residue, uint32_t Half, std::span<float* const> Channels);
    void ApplyWindow(std::vector<float>& Block, bool IsPreviousLong, bool IsNextLong) const;

    AkVorbisFormat m_Format;
    const AkVorbisCodebookMgr& m_Library;
    uint32_t m_BlockSizes[2];
    AkVorbisMdct m_Transforms[2];
    std::vector<float> m_Slopes[2]; // the rising half of each window

    std::vector<const AkVorbisCodebook*> m_Books;
    std::vector<VorbisFloor> m_Floors;
    std::vector<VorbisResidue> m_Residues;
    std::vector<VorbisMapping> m_Mappings;
    std::vector<VorbisMode> m_Modes;

    std::vector<float> m_Spectra[kMaxChannels];
    std::vector<float> m_Curves[kMaxChannels];
    std::vector<float> m_Blocks[kMaxChannels];
};

/** @brief How bright a step of the floor is: 256 steps of 140/256 dB, the top one 1. The specification prints it as a table. */
static float GetFloorValue(int32_t Step)
{
    static constexpr double kDecibelsPerStep = 140.0 / 256.0;
    static constexpr int32_t kTopStep = 255;
    static constexpr double kDecibelsPerDecade = 20.0;

    static const std::array<float, kTopStep + 1> s_Values = []
    {
        std::array<float, kTopStep + 1> Values = {};

        for (int32_t Index = 0; Index <= kTopStep; ++Index)
        {
            Values[static_cast<size_t>(Index)] =
                static_cast<float>(std::pow(10.0, (Index - kTopStep) * kDecibelsPerStep / kDecibelsPerDecade));
        }

        return Values;
    }();

    return s_Values[static_cast<size_t>(std::clamp(Step, 0, kTopStep))];
}

AkVorbisStream::AkVorbisStream(const AkVorbisFormat& Format, const AkVorbisCodebookMgr& Library)
    : m_Format(Format), m_Library(Library), m_BlockSizes{ 1u << Format.m_BlockSizeBits[0], 1u << Format.m_BlockSizeBits[1] },
      m_Transforms{ AkVorbisMdct(m_BlockSizes[0]), AkVorbisMdct(m_BlockSizes[1]) }
{
    for (uint32_t Kind = 0; Kind < 2; ++Kind)
    {
        const uint32_t Half = m_BlockSizes[Kind] / 2;
        m_Slopes[Kind].resize(Half);

        for (uint32_t Index = 0; Index < Half; ++Index)
        {
            const double Sine = std::sin((Index + 0.5) / m_BlockSizes[Kind] * std::numbers::pi);
            m_Slopes[Kind][Index] = static_cast<float>(std::sin(std::numbers::pi / 2.0 * Sine * Sine));
        }
    }
}

// ---- The setup: the specification's order, with the widths it gives and without its constants --------------------------

bool AkVorbisStream::ReadFloor(AkBitReader& Bits)
{
    static constexpr uint32_t kPositionLimit = 65;

    VorbisFloor Floor;
    Floor.m_Partitions.resize(Bits.Read(5));
    uint32_t ClassCount = 0;

    for (uint8_t& Class : Floor.m_Partitions)
    {
        Class = static_cast<uint8_t>(Bits.Read(4));
        ClassCount = std::max(ClassCount, Class + 1u);
    }

    Floor.m_Classes.resize(ClassCount);

    for (VorbisFloor::Class& Class : Floor.m_Classes)
    {
        Class.m_Dimensions = Bits.Read(3) + 1;
        Class.m_SubclassBits = Bits.Read(2);
        Class.m_MasterBook = Class.m_SubclassBits != 0 ? Bits.Read(8) : 0;

        for (uint32_t Index = 0; Index < 1u << Class.m_SubclassBits; ++Index)
        {
            Class.m_Books[Index] = static_cast<int32_t>(Bits.Read(8)) - 1;
        }
    }

    Floor.m_Multiplier = Bits.Read(2) + 1;
    const uint32_t PositionBits = Bits.Read(4);
    Floor.m_Positions = { 0, 1u << PositionBits };

    for (const uint8_t Class : Floor.m_Partitions)
    {
        for (uint32_t Index = 0; Index < Floor.m_Classes[Class].m_Dimensions; ++Index)
        {
            Floor.m_Positions.push_back(Bits.Read(PositionBits));
        }
    }

    const uint32_t Count = static_cast<uint32_t>(Floor.m_Positions.size());

    if (Count > kPositionLimit)
    {
        return false;
    }

    for (uint32_t Point = 0; Point < Count; ++Point)
    {
        Floor.m_Sorted.push_back(Point);
        uint32_t Below = 0;
        uint32_t Above = 1;

        for (uint32_t Other = 0; Other < Point; ++Other)
        {
            const uint32_t Position = Floor.m_Positions[Other];
            Below = Position < Floor.m_Positions[Point] && Position > Floor.m_Positions[Below] ? Other : Below;
            Above = Position > Floor.m_Positions[Point] && Position < Floor.m_Positions[Above] ? Other : Above;
        }

        Floor.m_Below.push_back(Below);
        Floor.m_Above.push_back(Above);
    }

    std::sort(Floor.m_Sorted.begin(), Floor.m_Sorted.end(),
              [&Floor](uint32_t Left, uint32_t Right) { return Floor.m_Positions[Left] < Floor.m_Positions[Right]; });
    m_Floors.push_back(std::move(Floor));

    return true;
}

bool AkVorbisStream::ReadResidue(AkBitReader& Bits)
{
    static constexpr uint32_t kLastType = 2;

    VorbisResidue Residue;
    Residue.m_Type = Bits.Read(2);
    Residue.m_Begin = Bits.Read(24);
    Residue.m_End = Bits.Read(24);
    Residue.m_PartitionSize = Bits.Read(24) + 1;
    Residue.m_Books.resize(Bits.Read(6) + size_t{ 1 });
    Residue.m_ClassBook = Bits.Read(8);
    std::vector<uint32_t> Cascades;

    for (size_t Class = 0; Class < Residue.m_Books.size(); ++Class)
    {
        const uint32_t Low = Bits.Read(3);
        const uint32_t High = Bits.ReadFlag() ? Bits.Read(5) : 0;
        Cascades.push_back(High << 3 | Low);
    }

    for (size_t Class = 0; Class < Residue.m_Books.size(); ++Class)
    {
        for (uint32_t Pass = 0; Pass < VorbisResidue::kPassCount; ++Pass)
        {
            Residue.m_Books[Class][Pass] = (Cascades[Class] >> Pass & 1) != 0 ? static_cast<int32_t>(Bits.Read(8)) : -1;
        }
    }

    const bool IsKnown = Residue.m_Type <= kLastType && GetBook(Residue.m_ClassBook) != nullptr;
    m_Residues.push_back(std::move(Residue));

    return IsKnown;
}

bool AkVorbisStream::ReadMapping(AkBitReader& Bits)
{
    const uint32_t ChannelBits = static_cast<uint32_t>(std::bit_width(m_Format.m_ChannelCount - 1u));

    VorbisMapping Mapping;
    const uint32_t SubmapCount = Bits.ReadFlag() ? Bits.Read(4) + 1 : 1;

    if (Bits.ReadFlag())
    {
        Mapping.m_Couplings.resize(Bits.Read(8) + size_t{ 1 });

        for (VorbisMapping::Coupling& Pair : Mapping.m_Couplings)
        {
            Pair.m_Magnitude = Bits.Read(ChannelBits);
            Pair.m_Angle = Bits.Read(ChannelBits);

            if (Pair.m_Magnitude >= m_Format.m_ChannelCount || Pair.m_Angle >= m_Format.m_ChannelCount)
            {
                return false;
            }
        }
    }

    Bits.Skip(2); // reserved

    for (uint32_t Channel = 0; SubmapCount > 1 && Channel < m_Format.m_ChannelCount; ++Channel)
    {
        Mapping.m_Mux[Channel] = static_cast<uint8_t>(Bits.Read(4));

        if (Mapping.m_Mux[Channel] >= SubmapCount)
        {
            return false;
        }
    }

    for (uint32_t Submap = 0; Submap < SubmapCount; ++Submap)
    {
        Bits.Skip(8); // the unused time transform
        Mapping.m_Floors.push_back(static_cast<uint8_t>(Bits.Read(8)));
        Mapping.m_Residues.push_back(static_cast<uint8_t>(Bits.Read(8)));

        if (Mapping.m_Floors.back() >= m_Floors.size() || Mapping.m_Residues.back() >= m_Residues.size())
        {
            return false;
        }
    }

    m_Mappings.push_back(std::move(Mapping));

    return true;
}

bool AkVorbisStream::ReadSetup(std::span<const uint8_t> Packet)
{
    static constexpr uint32_t kBookNumberBits = 10;

    AkBitReader Bits(Packet);
    m_Books.resize(Bits.Read(8) + size_t{ 1 });

    for (const AkVorbisCodebook*& Book : m_Books)
    {
        Book = m_Library.Find(Bits.Read(kBookNumberBits));

        if (Book == nullptr)
        {
            return false;
        }
    }

    const auto ReadList = [this, &Bits](bool (AkVorbisStream::*ReadOne)(AkBitReader&))
    {
        const uint32_t Count = Bits.Read(6) + 1;
        bool IsFine = true;

        for (uint32_t Index = 0; Index < Count && IsFine; ++Index)
        {
            IsFine = (this->*ReadOne)(Bits);
        }

        return IsFine;
    };

    if (!ReadList(&AkVorbisStream::ReadFloor) || !ReadList(&AkVorbisStream::ReadResidue) || !ReadList(&AkVorbisStream::ReadMapping))
    {
        return false;
    }

    m_Modes.resize(Bits.Read(6) + size_t{ 1 });

    for (VorbisMode& Mode : m_Modes)
    {
        Mode.m_bLong = Bits.ReadFlag();
        Mode.m_Mapping = Bits.Read(8);

        if (Mode.m_Mapping >= m_Mappings.size())
        {
            return false;
        }
    }

    return !Bits.IsPastEnd();
}

// ---- The packets -------------------------------------------------------------------------------------------------------

/** @brief The specification's floor 1 decode and both steps of its curve. False when the channel is silent in this block. */
bool AkVorbisStream::DecodeFloor(AkBitReader& Bits, const VorbisFloor& Floor, uint32_t Half, std::vector<float>& Curve)
{
    static constexpr int32_t kRanges[] = { 256, 128, 86, 64 };

    if (!Bits.ReadFlag())
    {
        return false;
    }

    const int32_t Range = kRanges[Floor.m_Multiplier - 1];
    const uint32_t RangeBits = static_cast<uint32_t>(std::bit_width(static_cast<uint32_t>(Range - 1)));
    std::vector<int32_t> Heights = { static_cast<int32_t>(Bits.Read(RangeBits)), static_cast<int32_t>(Bits.Read(RangeBits)) };

    for (const uint8_t ClassNumber : Floor.m_Partitions)
    {
        const VorbisFloor::Class& Class = Floor.m_Classes[ClassNumber];
        const AkVorbisCodebook* Master = GetBook(Class.m_MasterBook);
        int32_t Choice = Class.m_SubclassBits != 0 && Master != nullptr ? Master->DecodeEntry(Bits) : 0;

        for (uint32_t Index = 0; Index < Class.m_Dimensions; ++Index)
        {
            const int32_t BookNumber = Class.m_Books[Choice & ((1 << Class.m_SubclassBits) - 1)];
            const AkVorbisCodebook* Book = BookNumber >= 0 ? GetBook(static_cast<uint32_t>(BookNumber)) : nullptr;
            Choice >>= Class.m_SubclassBits;
            Heights.push_back(Book != nullptr ? Book->DecodeEntry(Bits) : 0);
        }
    }

    if (Bits.IsPastEnd())
    {
        return false;
    }

    // Step 1: every point is stored as its distance from the line between its neighbours.
    std::vector<bool> IsUsed(Heights.size(), false);
    IsUsed[0] = true;
    IsUsed[1] = true;

    for (size_t Point = 2; Point < Heights.size(); ++Point)
    {
        const uint32_t Below = Floor.m_Below[Point];
        const uint32_t Above = Floor.m_Above[Point];
        const int32_t Distance = static_cast<int32_t>(Floor.m_Positions[Above] - Floor.m_Positions[Below]);
        const int32_t Rise = Heights[Above] - Heights[Below];
        const int32_t Offset = std::abs(Rise) * static_cast<int32_t>(Floor.m_Positions[Point] - Floor.m_Positions[Below]) / Distance;
        const int32_t Predicted = Rise < 0 ? Heights[Below] - Offset : Heights[Below] + Offset;

        const int32_t Value = Heights[Point];
        const int32_t RoomAbove = Range - Predicted;
        const int32_t RoomBelow = Predicted;
        const int32_t Room = 2 * std::min(RoomAbove, RoomBelow);

        if (Value == 0)
        {
            Heights[Point] = Predicted;
            continue;
        }

        IsUsed[Point] = true;
        IsUsed[Below] = true;
        IsUsed[Above] = true;

        if (Value >= Room)
        {
            Heights[Point] = RoomAbove > RoomBelow ? Value - RoomBelow + Predicted : Predicted - Value + RoomAbove - 1;
        }
        else
        {
            Heights[Point] = (Value & 1) != 0 ? Predicted - (Value + 1) / 2 : Predicted + Value / 2;
        }
    }

    // Step 2: lines between the used points, drawn as the specification draws them, in whole numbers.
    const int32_t Multiplier = static_cast<int32_t>(Floor.m_Multiplier);
    const int32_t Width = static_cast<int32_t>(Half);
    int32_t FromX = 0;
    int32_t FromY = Heights[Floor.m_Sorted[0]] * Multiplier;

    for (size_t Index = 1; Index < Floor.m_Sorted.size(); ++Index)
    {
        const uint32_t Point = Floor.m_Sorted[Index];

        if (!IsUsed[Point])
        {
            continue;
        }

        const int32_t ToX = static_cast<int32_t>(Floor.m_Positions[Point]);
        const int32_t ToY = Heights[Point] * Multiplier;
        const int32_t Length = ToX - FromX;
        const int32_t Whole = (ToY - FromY) / Length;
        const int32_t Fraction = std::abs(ToY - FromY) - std::abs(Whole * Length);
        const int32_t Step = ToY < FromY ? -1 : 1;
        int32_t Error = 0;

        for (int32_t X = FromX, Y = FromY; X < std::min(ToX, Width); ++X)
        {
            Curve[static_cast<size_t>(X)] = GetFloorValue(Y);
            Error += Fraction;
            Y += Whole;

            if (Error >= Length)
            {
                Error -= Length;
                Y += Step;
            }
        }

        FromX = ToX;
        FromY = ToY;
    }

    for (int32_t X = FromX; X < Width; ++X)
    {
        Curve[static_cast<size_t>(X)] = GetFloorValue(FromY);
    }

    return true;
}

/** @brief Adds a residue to the channels' spectra. Type 2 treats all channels as one, woven together; null for a silent one. */
void AkVorbisStream::DecodeResidue(AkBitReader& Bits, const VorbisResidue& Residue, uint32_t Half, std::span<float* const> Channels)
{
    static constexpr uint32_t kSpread = 0;
    static constexpr uint32_t kWoven = 2;

    const bool IsWoven = Residue.m_Type == kWoven;
    const uint32_t ChannelCount = static_cast<uint32_t>(Channels.size());
    const uint32_t VectorCount = IsWoven ? 1 : ChannelCount;
    const uint32_t Length = IsWoven ? Half * ChannelCount : Half;
    const uint32_t Begin = std::min(Residue.m_Begin, Length);
    const uint32_t PartitionCount = (std::min(Residue.m_End, Length) - Begin) / Residue.m_PartitionSize;
    const AkVorbisCodebook& ClassBook = *GetBook(Residue.m_ClassBook);
    const uint32_t ClassesPerWord = ClassBook.GetDimensions();
    const uint32_t ClassCount = static_cast<uint32_t>(Residue.m_Books.size());
    std::vector<uint32_t> Classes(size_t{ VectorCount } * (PartitionCount + ClassesPerWord));

    const auto Add = [&](uint32_t Vector, uint32_t Position, float Value)
    {
        const uint32_t Channel = IsWoven ? Position % ChannelCount : Vector;
        const uint32_t Index = IsWoven ? Position / ChannelCount : Position;

        if (Channels[Channel] != nullptr)
        {
            Channels[Channel][Index] += Value;
        }
    };

    for (uint32_t Pass = 0; Pass < VorbisResidue::kPassCount; ++Pass)
    {
        for (uint32_t Partition = 0; Partition < PartitionCount;)
        {
            if (Pass == 0)
            {
                for (uint32_t Vector = 0; Vector < VectorCount; ++Vector)
                {
                    if (!IsWoven && Channels[Vector] == nullptr)
                    {
                        continue;
                    }

                    uint32_t Word = static_cast<uint32_t>(ClassBook.DecodeEntry(Bits));

                    if (Bits.IsPastEnd() || Word == static_cast<uint32_t>(AkVorbisCodebook::kNoEntry))
                    {
                        return; // a packet may end early; the rest is silence
                    }

                    for (uint32_t Index = ClassesPerWord; Index > 0; --Index)
                    {
                        Classes[size_t{ Vector } * (PartitionCount + ClassesPerWord) + Partition + Index - 1] = Word % ClassCount;
                        Word /= ClassCount;
                    }
                }
            }

            for (uint32_t Index = 0; Index < ClassesPerWord && Partition < PartitionCount; ++Index, ++Partition)
            {
                for (uint32_t Vector = 0; Vector < VectorCount; ++Vector)
                {
                    if (!IsWoven && Channels[Vector] == nullptr)
                    {
                        continue;
                    }

                    const uint32_t Class = Classes[size_t{ Vector } * (PartitionCount + ClassesPerWord) + Partition];
                    const int32_t BookNumber = Residue.m_Books[Class][Pass];
                    const AkVorbisCodebook* Book = BookNumber >= 0 ? GetBook(static_cast<uint32_t>(BookNumber)) : nullptr;

                    if (Book == nullptr || !Book->HasValues())
                    {
                        continue;
                    }

                    const uint32_t Offset = Begin + Partition * Residue.m_PartitionSize;
                    const uint32_t Dimensions = Book->GetDimensions();
                    const uint32_t WordCount = Residue.m_PartitionSize / Dimensions;

                    for (uint32_t Word = 0; Word < WordCount; ++Word)
                    {
                        const int32_t Entry = Book->DecodeEntry(Bits);

                        if (Bits.IsPastEnd() || Entry == AkVorbisCodebook::kNoEntry)
                        {
                            return;
                        }

                        const float* Values = Book->GetValues(Entry);

                        for (uint32_t Dimension = 0; Dimension < Dimensions; ++Dimension)
                        {
                            const uint32_t Place = Residue.m_Type == kSpread ? Word + Dimension * WordCount : Word * Dimensions + Dimension;
                            Add(Vector, Offset + Place, Values[Dimension]);
                        }
                    }
                }
            }
        }
    }
}

/** @brief A long block between short ones rises and falls as steeply as they do. */
void AkVorbisStream::ApplyWindow(std::vector<float>& Block, bool IsPreviousLong, bool IsNextLong) const
{
    const size_t Size = Block.size();
    const std::vector<float>& Rise = m_Slopes[IsPreviousLong ? 1 : 0];
    const std::vector<float>& Fall = m_Slopes[IsNextLong ? 1 : 0];
    const size_t RiseStart = Size / 4 - Rise.size() / 2;
    const size_t FallStart = Size * 3 / 4 - Fall.size() / 2;

    std::fill_n(Block.begin(), RiseStart, 0.0f);

    for (size_t Index = 0; Index < Rise.size(); ++Index)
    {
        Block[RiseStart + Index] *= Rise[Index];
    }

    for (size_t Index = 0; Index < Fall.size(); ++Index)
    {
        Block[FallStart + Index] *= Fall[Fall.size() - 1 - Index];
    }

    std::fill(Block.begin() + static_cast<ptrdiff_t>(FallStart + Fall.size()), Block.end(), 0.0f);
}

uint32_t AkVorbisStream::PeekMode(std::span<const uint8_t> Packet) const noexcept
{
    const uint32_t ModeBits = static_cast<uint32_t>(std::bit_width(m_Modes.size() - 1));
    const uint32_t Mode = AkBitReader(Packet).Read(ModeBits);

    return Mode < m_Modes.size() ? Mode : 0;
}

bool AkVorbisStream::DecodePacket(std::span<const uint8_t> Packet, bool IsPreviousLong, bool IsNextLong)
{
    const VorbisMode& Mode = m_Modes[PeekMode(Packet)];
    const VorbisMapping& Mapping = m_Mappings[Mode.m_Mapping];
    const uint32_t Size = m_BlockSizes[Mode.m_bLong ? 1 : 0];
    const uint32_t Half = Size / 2;
    const uint32_t ChannelCount = m_Format.m_ChannelCount;
    bool IsSilent[kMaxChannels] = {};

    AkBitReader Bits(Packet);
    Bits.Skip(static_cast<uint32_t>(std::bit_width(m_Modes.size() - 1)));

    for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
    {
        m_Curves[Channel].assign(Half, 0.0f);
        m_Spectra[Channel].assign(Half, 0.0f);
        IsSilent[Channel] = !DecodeFloor(Bits, m_Floors[Mapping.m_Floors[Mapping.m_Mux[Channel]]], Half, m_Curves[Channel]);
    }

    // Coupled channels share what they have, so one that is heard needs the other's residue too.
    for (const VorbisMapping::Coupling& Pair : Mapping.m_Couplings)
    {
        if (!IsSilent[Pair.m_Magnitude] || !IsSilent[Pair.m_Angle])
        {
            IsSilent[Pair.m_Magnitude] = false;
            IsSilent[Pair.m_Angle] = false;
        }
    }

    for (size_t Submap = 0; Submap < Mapping.m_Residues.size(); ++Submap)
    {
        std::vector<float*> Channels;
        bool IsAnyHeard = false;

        for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
        {
            if (Mapping.m_Mux[Channel] == Submap)
            {
                Channels.push_back(IsSilent[Channel] ? nullptr : m_Spectra[Channel].data());
                IsAnyHeard = IsAnyHeard || !IsSilent[Channel];
            }
        }

        if (IsAnyHeard)
        {
            DecodeResidue(Bits, m_Residues[Mapping.m_Residues[Submap]], Half, Channels);
        }
    }

    for (auto Pair = Mapping.m_Couplings.rbegin(); Pair != Mapping.m_Couplings.rend(); ++Pair)
    {
        for (uint32_t Index = 0; Index < Half; ++Index)
        {
            float& Magnitude = m_Spectra[Pair->m_Magnitude][Index];
            float& Angle = m_Spectra[Pair->m_Angle][Index];
            const float M = Magnitude;
            const float A = Angle;
            const float Other = (M > 0.0f) == (A > 0.0f) ? M - A : M + A;

            Magnitude = A > 0.0f ? M : Other;
            Angle = A > 0.0f ? Other : M;
        }
    }

    for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
    {
        for (uint32_t Index = 0; Index < Half; ++Index)
        {
            m_Spectra[Channel][Index] *= m_Curves[Channel][Index];
        }

        m_Blocks[Channel].resize(Size);
        m_Transforms[Mode.m_bLong ? 1 : 0].Inverse(m_Spectra[Channel].data(), m_Blocks[Channel].data());
        ApplyWindow(m_Blocks[Channel], Mode.m_bLong && IsPreviousLong, Mode.m_bLong && IsNextLong);
    }

    return true;
}

/** @brief The body of the first chunk of that name; empty when there is none. */
static std::span<const uint8_t> FindChunk(std::span<const uint8_t> File, const char (&Name)[5])
{
    static constexpr size_t kRiffHeaderSize = 12;

    for (size_t Offset = kRiffHeaderSize; Offset + sizeof(RiffChunk) <= File.size();)
    {
        RiffChunk Chunk;
        memcpy(&Chunk, File.data() + Offset, sizeof(Chunk));
        Offset += sizeof(Chunk);
        const size_t Size = std::min<size_t>(Chunk.m_Size, File.size() - Offset);

        if (memcmp(Chunk.m_Name, Name, sizeof(Chunk.m_Name)) == 0)
        {
            return File.subspan(Offset, Size);
        }

        Offset += Size;
    }

    return {};
}

// ---- Reading piece by piece ------------------------------------------------------------------------------------------------------

/** @brief The loop of the file's "smpl" chunk; without one the whole file. */
static void ReadLoop(std::span<const uint8_t> File, AkMediaFormat& Format)
{
    static constexpr size_t kLoopCountOffset = 28;
    static constexpr size_t kLoopStartOffset = 44;
    static constexpr size_t kLoopEndOffset = 48; // the last frame of the loop

    const std::span<const uint8_t> Sampler = FindChunk(File, "smpl");
    uint32_t LoopCount = 0;
    uint32_t Start = 0;
    uint32_t Last = 0;
    Format.m_LoopEnd = Format.m_FrameCount;

    if (Sampler.size() < kLoopEndOffset + sizeof(Last))
    {
        return;
    }

    memcpy(&LoopCount, Sampler.data() + kLoopCountOffset, sizeof(LoopCount));
    memcpy(&Start, Sampler.data() + kLoopStartOffset, sizeof(Start));
    memcpy(&Last, Sampler.data() + kLoopEndOffset, sizeof(Last));

    if (LoopCount != 0 && Start < Last && Last < Format.m_FrameCount)
    {
        Format.m_LoopStart = Start;
        Format.m_LoopEnd = uint64_t{ Last } + 1;
    }
}

AkVorbisReader::~AkVorbisReader(void) = default;

std::unique_ptr<AkVorbisReader> AkVorbisReader::Open(std::shared_ptr<const std::vector<uint8_t>> File, const AkVorbisCodebookMgr& Library)
{
    static constexpr uint16_t kVorbisTag = 0xFFFF;
    static constexpr uint8_t kMinBlockBits = 6;
    static constexpr uint8_t kMaxBlockBits = 13;

    const std::span<const uint8_t> FormatBytes = FindChunk(*File, "fmt ");
    const std::span<const uint8_t> Data = FindChunk(*File, "data");
    AkVorbisFormat Format = {};

    if (FormatBytes.size() < sizeof(Format))
    {
        capgras::Log("a sound has no Vorbis format chunk");
        return nullptr;
    }

    memcpy(&Format, FormatBytes.data(), sizeof(Format));

    const bool HasBlocks = Format.m_BlockSizeBits[0] >= kMinBlockBits && Format.m_BlockSizeBits[0] <= Format.m_BlockSizeBits[1] &&
                           Format.m_BlockSizeBits[1] <= kMaxBlockBits;
    const size_t SetupOffset = Format.m_SeekTableSize + sizeof(uint16_t);

    if (Format.m_FormatTag != kVorbisTag || Format.m_ChannelCount == 0 || Format.m_ChannelCount > kMaxChannels || !HasBlocks ||
        SetupOffset > Format.m_AudioOffset || Format.m_AudioOffset > Data.size())
    {
        capgras::Log("a sound of format 0x%04X with %u channels cannot be decoded", Format.m_FormatTag, Format.m_ChannelCount);
        return nullptr;
    }

    std::unique_ptr<AkVorbisReader> Reader(new AkVorbisReader());
    Reader->m_Format.m_ChannelCount = Format.m_ChannelCount;
    Reader->m_Format.m_SampleRate = Format.m_SampleRate;
    Reader->m_Format.m_FrameCount = Format.m_FrameCount;
    ReadLoop(*File, Reader->m_Format);
    Reader->m_File = std::move(File);
    Reader->m_Stream = std::make_unique<AkVorbisStream>(Format, Library);

    if (!Reader->m_Stream->ReadSetup(Data.subspan(SetupOffset, Format.m_AudioOffset - SetupOffset)) ||
        !Reader->FindPackets(Data.subspan(Format.m_AudioOffset)))
    {
        capgras::Log("a sound is damaged");
        return nullptr;
    }

    return Reader;
}

/** @brief Each block's middle lies a quarter of both blocks after the last one's; the middle of the first is the start of the sound. */
bool AkVorbisReader::FindPackets(std::span<const uint8_t> Bytes)
{
    for (size_t Offset = 0; Offset + sizeof(uint16_t) <= Bytes.size();)
    {
        uint16_t Size = 0;
        memcpy(&Size, Bytes.data() + Offset, sizeof(Size));
        Offset += sizeof(Size);

        if (Size > Bytes.size() - Offset)
        {
            return false;
        }

        Packet Next;
        Next.m_Bytes = Bytes.subspan(Offset, Size);
        Next.m_bLong = m_Stream->IsLong(Next.m_Bytes);

        if (!m_Packets.empty())
        {
            const Packet& Last = m_Packets.back();
            Next.m_Middle = Last.m_Middle + (int64_t{ m_Stream->GetBlockSize(Last.m_bLong) } + m_Stream->GetBlockSize(Next.m_bLong)) / 4;
        }

        m_Packets.push_back(Next);
        Offset += Size;
    }

    return true;
}

void AkVorbisReader::DecodeNext(void)
{
    const Packet& Current = m_Packets[m_NextPacket];
    const bool IsPreviousLong = m_NextPacket > 0 ? m_Packets[m_NextPacket - 1].m_bLong : Current.m_bLong;
    const bool IsNextLong = m_NextPacket + 1 < m_Packets.size() ? m_Packets[m_NextPacket + 1].m_bLong : Current.m_bLong;
    const int64_t Size = m_Stream->GetBlockSize(Current.m_bLong);
    const int64_t Start = Current.m_Middle - Size / 2;
    const uint32_t ChannelCount = m_Format.m_ChannelCount;

    // What has been read is not needed any more.
    const int64_t Used = std::clamp<int64_t>(m_Position - m_FirstFrame, 0, static_cast<int64_t>(m_Decoded.size() / ChannelCount));
    m_Decoded.erase(m_Decoded.begin(), m_Decoded.begin() + static_cast<ptrdiff_t>(Used * ChannelCount));
    m_FirstFrame += Used;

    const int64_t End = std::min<int64_t>(Current.m_Middle + Size / 2, static_cast<int64_t>(m_Format.m_FrameCount));

    if (End > m_FirstFrame)
    {
        m_Decoded.resize(std::max(m_Decoded.size(), static_cast<size_t>((End - m_FirstFrame) * ChannelCount)), 0.0f);
    }

    if (m_Stream->DecodePacket(Current.m_Bytes, IsPreviousLong, IsNextLong))
    {
        for (int64_t Frame = std::max(Start, m_FirstFrame); Frame < End; ++Frame)
        {
            for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
            {
                m_Decoded[static_cast<size_t>((Frame - m_FirstFrame) * ChannelCount + Channel)] +=
                    m_Stream->GetBlock(Channel)[static_cast<size_t>(Frame - Start)];
            }
        }
    }

    ++m_NextPacket;

    // The next block is silent up to this one's middle.
    m_FinishedEnd = m_NextPacket < m_Packets.size() ? Current.m_Middle : static_cast<int64_t>(m_Format.m_FrameCount);
}

uint32_t AkVorbisReader::Read(float* Output, uint32_t FrameCount)
{
    const uint32_t ChannelCount = m_Format.m_ChannelCount;
    uint32_t Done = 0;

    while (Done < FrameCount && m_Position < static_cast<int64_t>(m_Format.m_FrameCount))
    {
        const int64_t Ready = std::min(m_FinishedEnd, static_cast<int64_t>(m_Format.m_FrameCount)) - m_Position;

        if (Ready > 0)
        {
            const auto Count = static_cast<uint32_t>(std::min<int64_t>(Ready, FrameCount - Done));
            const size_t First = static_cast<size_t>((m_Position - m_FirstFrame) * ChannelCount);

            // A file whose packets end too early goes on in silence.
            const size_t Wanted = size_t{ Count } * ChannelCount;
            const size_t There = First < m_Decoded.size() ? std::min(Wanted, m_Decoded.size() - First) : 0;
            std::copy_n(m_Decoded.begin() + static_cast<ptrdiff_t>(std::min(First, m_Decoded.size())), There, Output);
            std::fill_n(Output + There, Wanted - There, 0.0f);

            Output += Wanted;
            Done += Count;
            m_Position += Count;
            continue;
        }

        if (m_NextPacket >= m_Packets.size())
        {
            m_FinishedEnd = static_cast<int64_t>(m_Format.m_FrameCount);
            continue;
        }

        DecodeNext();
    }

    return Done;
}

/** @brief Starts again two packets before the place: the block that ends there needs its neighbour's half. */
void AkVorbisReader::Seek(uint64_t Frame)
{
    m_Position = static_cast<int64_t>(std::min(Frame, m_Format.m_FrameCount));

    const auto IsBehind = [this](const Packet& Candidate) { return Candidate.m_Middle > m_Position; };
    const auto Next = static_cast<size_t>(std::find_if(m_Packets.begin(), m_Packets.end(), IsBehind) - m_Packets.begin());

    m_NextPacket = Next > 0 ? Next - 1 : 0;
    m_Decoded.clear();
    m_FirstFrame = m_NextPacket < m_Packets.size() ? std::max<int64_t>(m_Packets[m_NextPacket].m_Middle, 0) : m_Position;
    m_FinishedEnd = m_FirstFrame;
}
