#include "wwise/CAkSinkFile.h"

#include <thread>

#include "capgras/Log.h"
#include "wwise/AkTypes.h"

/** @brief The start of a WAV file with floats, everything before the samples. */
struct WavHeader
{
    static constexpr uint16_t kFloatFormat = 3;
    static constexpr uint32_t kFormatSize = 16;

    char m_Riff[4] = { 'R', 'I', 'F', 'F' };
    uint32_t m_FileSize = 0; // behind this number
    char m_Wave[4] = { 'W', 'A', 'V', 'E' };
    char m_Fmt[4] = { 'f', 'm', 't', ' ' };
    uint32_t m_FormatSize = kFormatSize;
    uint16_t m_Format = kFloatFormat;
    uint16_t m_ChannelCount = kAkOutputChannels;
    uint32_t m_SampleRate = kAkSampleRate;
    uint32_t m_BytesPerSecond = kAkSampleRate * kAkOutputChannels * sizeof(float);
    uint16_t m_FrameSize = kAkOutputChannels * sizeof(float);
    uint16_t m_SampleBits = 8 * sizeof(float);
    char m_Data[4] = { 'd', 'a', 't', 'a' };
    uint32_t m_DataSize = 0;
};

static_assert(sizeof(WavHeader) == 44);

bool CAkSinkFile::Start(const std::string& Path)
{
    m_File.open(Path, std::ios::binary | std::ios::trunc);

    if (!m_File)
    {
        capgras::Log("%s cannot be written", Path.c_str());
        return false;
    }

    m_Start = std::chrono::steady_clock::now();
    WriteHeader();

    return true;
}

void CAkSinkFile::WriteHeader(void)
{
    static constexpr uint32_t kBeforeSize = 8; // the bytes that m_FileSize does not count

    WavHeader Header;
    Header.m_DataSize = static_cast<uint32_t>(m_FrameCount * Header.m_FrameSize);
    Header.m_FileSize = Header.m_DataSize + sizeof(Header) - kBeforeSize;
    m_File.seekp(0);
    m_File.write(reinterpret_cast<const char*>(&Header), sizeof(Header));
    m_File.seekp(0, std::ios::end);
}

bool CAkSinkFile::WaitForRoom(uint32_t Milliseconds) const
{
    const auto Due = m_Start + std::chrono::microseconds(m_FrameCount * std::micro::den / kAkSampleRate);
    const auto Latest = std::chrono::steady_clock::now() + std::chrono::milliseconds(Milliseconds);
    std::this_thread::sleep_until(std::min(Due, Latest));

    return Due <= Latest;
}

void CAkSinkFile::Submit(const std::vector<float>& Samples)
{
    m_File.write(reinterpret_cast<const char*>(Samples.data()), static_cast<std::streamsize>(Samples.size() * sizeof(float)));
    m_FrameCount += Samples.size() / kAkOutputChannels;
    WriteHeader();
}
