#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

/**
 * @brief Wwise's Vorbis: the ordinary format (Xiph's Vorbis I specification) with everything taken out that a game does not need. The
 * setup names its codebooks by number out of a library that is part of the engine, packets carry neither their type nor the shapes of
 * their neighbours, and a sound is a RIFF file with one block of packets. Written from the specification and from how the files look.
 */

/** @brief Reads a packet's bits, the lowest of each byte first. Past the end it reads zeros and says so. */
class AkBitReader
{
public:
    explicit AkBitReader(std::span<const uint8_t> Bytes) noexcept : m_Bytes(Bytes) {}

    uint32_t Read(uint32_t Count) noexcept;
    bool ReadFlag(void) noexcept { return Read(1) != 0; }

    /** @brief The next bits without taking them. */
    uint32_t Peek(uint32_t Count) const noexcept;
    void Skip(uint32_t Count) noexcept { m_Position += Count; }

    bool IsPastEnd(void) const noexcept { return m_Position > m_Bytes.size() * 8; }
    size_t GetPosition(void) const noexcept { return m_Position; }

private:
    std::span<const uint8_t> m_Bytes;
    size_t m_Position = 0; // in bits
};

/** @brief A codebook: which number a run of bits stands for, and which values that number stands for. */
class AkVorbisCodebook
{
public:
    static constexpr int32_t kNoEntry = -1;

    /** @brief Reads the engine's short form. False when it is not one. */
    bool Unpack(AkBitReader& Bits);

    /** @brief The next entry's number, or kNoEntry for bits that stand for nothing. */
    int32_t DecodeEntry(AkBitReader& Bits) const noexcept;

    uint32_t GetDimensions(void) const noexcept { return m_Dimensions; }

    /** @brief The values of an entry, one per dimension. */
    const float* GetValues(int32_t Entry) const noexcept { return m_Values.data() + size_t{ m_Dimensions } * static_cast<uint32_t>(Entry); }
    bool HasValues(void) const noexcept { return !m_Values.empty(); }

private:
    static constexpr uint32_t kFastBits = 10;

    /** @brief A code word, its first bit lowest. */
    struct Word
    {
        uint32_t m_Bits;
        int32_t m_Entry;
        uint8_t m_Length;
    };

    bool BuildWords(const std::vector<uint8_t>& Lengths);

    uint32_t m_Dimensions = 0;
    uint32_t m_EntryCount = 0;
    std::vector<int16_t> m_Fast; // by the next kFastBits bits: an index into m_Words, or -1
    std::vector<Word> m_Words;   // the shortest first
    std::vector<float> m_Values;
};

/**
 * @brief The engine's library of codebooks. It is not in this repository: it is read out of the player's own copy of the game's program,
 * where the linker put it (0x140D3AD40, measured).
 */
class AkVorbisCodebookMgr
{
public:
    /** @brief False when the program cannot be read or has no such table. */
    bool Load(const std::string& ProgramPath);

    const AkVorbisCodebook* Find(uint32_t Number) const noexcept { return Number < m_Books.size() ? &m_Books[Number] : nullptr; }
    size_t GetCount(void) const noexcept { return m_Books.size(); }

private:
    std::vector<AkVorbisCodebook> m_Books;
};

/** @brief The inverse transform of one block size. */
class AkVorbisMdct
{
public:
    /** @param BlockSize a power of two; half as many values go in as come out. */
    explicit AkVorbisMdct(uint32_t BlockSize);

    /** @brief Output[n] = sum over k of Input[k] * cos(2 pi / N * (n + 1/2 + N/4) * (k + 1/2)). Input and Output may not overlap. */
    void Inverse(const float* Input, float* Output);

private:
    struct Complex
    {
        float m_Real;
        float m_Imaginary;
    };

    void Transform(void);

    uint32_t m_BlockSize;
    std::vector<Complex> m_Twist;   // before and after the Fourier transform
    std::vector<Complex> m_Roots;
    std::vector<uint32_t> m_Order;
    std::vector<Complex> m_Work;
    std::vector<float> m_Cosine;    // the DCT-IV in the middle
};

/** @brief A sound's samples, one channel after the other in every frame. */
struct AkPcm
{
    uint32_t m_ChannelCount = 0;
    uint32_t m_SampleRate = 0;
    std::vector<float> m_Samples;

    uint64_t GetFrameCount(void) const noexcept { return m_ChannelCount != 0 ? m_Samples.size() / m_ChannelCount : 0; }
};

/** @brief Decodes a whole .wem file. False with a line in the log when it is damaged or of another codec. */
bool AkDecodeVorbis(std::span<const uint8_t> File, const AkVorbisCodebookMgr& Library, AkPcm& Result);
